#include "save_game.hpp"
#include "campaign.hpp"
#include "play.hpp"

#include <chrono>
#include <cstdio>

namespace {
double wallSeconds() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

// Later region loads in this run already share the live damage clock.
// Surveying a destination or sitting in a menu is not time spent offline.
double sessionStart() {
    static const double started=wallSeconds();
    return started;
}
}

WorldSave::WorldSave(const std::filesystem::path& directory,const town::Plan& plan,Play& play,battle::Campaign& campaign,
                     saves::Read scope)
    : play_(play),campaign_(campaign),location_(saves::location(directory,plan)),history_(plan.frame(),&plan) {
    sessionStart();
    saves::Snapshot s;
    const auto result=saves::read(location_,s,scope);
    if (result==saves::Result::Empty) return;
    if (result==saves::Result::Error || (result==saves::Result::Loaded && !restore(plan,s))) {
        std::fprintf(stderr,"Unreadable world save for seed %llu, region %u. Saving disabled for this visit.\n",
                     static_cast<unsigned long long>(location_.seed),location_.region);
        enabled_=false;
        return;
    }
    loaded_=result==saves::Result::Loaded;
    daylight_=s.clock.daylight;
    play_.steps_=s.clock.steps;
    play_.time_=s.clock.seconds;
    play_.duty_.restore(std::move(s.record));
}

WorldSave::~WorldSave() { flush(); }

// The old chart is still live while a neighbouring window is being built.
// Keep the most recent in-memory fires, including damage newer than the
// worker's read. No physics IDs or streamed collider ownership migrate.
void WorldSave::transferDamage(Play& from,Play& to) {
    const auto cell=[](std::uint64_t id) {
        return grid::CellCoord{int(std::uint32_t(id>>32)),int(std::uint32_t(id))};
    };
    auto& fences=from.fences_;
    while (!fences.cells_.empty()) fences.remove(cell(fences.cells_.begin()->first));
    to.fences_.burning_=std::move(fences.burning_);
    to.fences_.fallen_=std::move(fences.fallen_);
    to.fences_.unloadedDamage_=std::move(fences.unloadedDamage_);
    to.shotPanes_=std::move(from.shotPanes_);
    auto& fire=to.fires_;
    fire=std::move(from.fires_);
    std::vector<std::uint64_t> loaded;
    for (const auto& [id,grove]:fire.groves_) if (grove.loaded) loaded.push_back(id);
    for (const auto id:loaded) fire.unload(cell(id));
    for (const auto& [id,state]:fire.changes_)
        if (fire.queued_.insert(id).second) fire.dirty_.push_back(id);
    to.steps_=from.steps_;
    to.time_=from.time_;
    to.duty_.restore(from.duty_.snapshot());
}

void WorldSave::handoff(WorldSave& departing) {
    // The destination still belongs to this chart, so its worker can
    // finish there without holding the player at the loading screen.
    neighbours_=std::move(departing.neighbours_);
    departing.flush();
    transferDamage(departing.play_,play_);
    history_=std::move(departing.history_);
    history_.relocate(play_.plan_);
    recovered_=departing.recovered_;
    started_=departing.started_;
    daylight_=departing.daylight_;
    loaded_=departing.loaded_;
    enabled_=enabled_ && departing.enabled_;
    departing.enabled_=false;
}

bool WorldSave::restore(const town::Plan& plan,saves::Snapshot& s) {
    auto& r=s.region;
    for (const auto& cell:s.cells) {
        const auto coord=cell.damage.coord;
        if (std::abs(double(coord.x))>plan.bounds().halfCells.x+2. ||
            std::abs(double(coord.z))>plan.bounds().halfCells.y+2.) return false;
        for (const auto& p:cell.panels) if (std::abs(glm::length(p.rotation)-1.f)>.002f) return false;
        for (const auto& w:cell.glass) if (w.panes.size()>gen::kMaxBrokenPanes) return false;
    }
    if (s.hasCampaign && !campaign_.restore(plan,std::move(r.battles))) return false;
    auto& scene=play_.fires_;
    auto& fences=play_.fences_;
    recovered_=fire::History::recover(plan.frame(),location_.region,r,s.cells,sessionStart(),&plan);
    scene.now_=r.fireTime;
    history_.restore(std::move(r.stands));
    for (auto& cell:s.cells) {
        const auto id=grid::key(cell.damage.coord);
        scene.changes_[id]=std::move(cell.damage);
        if (scene.queued_.insert(id).second) scene.dirty_.push_back(id);
        for (auto& w:cell.glass) play_.shotPanes_[id][w.seed]=std::move(w.panes);
        for (const auto& p:cell.panels) {
            const auto q=p.rotation;
            fences.fallen_[id].push_back({p.index,p.rest,phys::toJoltPos(p.at),JPH::Quat(q.x,q.y,q.z,q.w),
                                          phys::toJolt(p.linear),phys::toJolt(p.angular),p.active});
        }
    }
    for (const auto& b:r.burning)
        fences.burning_.push_back({b.cell,b.index,b.local,b.at,b.age,b.duration});
    for (auto& b:r.fires) {
        const auto* structure=scene.state(b.cell,b.view.seed);
        if (structure && (!structure->ruined() || (b.collapse>=0. && !b.slot && structure->stage==b.view.stage)) &&
            b.slot<=structure->extra.size())
            scene.buildings_.push_back(std::move(b));
    }
    scene.embers_=std::move(r.embers);
    ++scene.revision_;
    return true;
}

saves::Snapshot WorldSave::capture() {
    saves::Snapshot s;
    s.clock={play_.steps_,*daylight_,play_.time_};
    s.record=play_.duty_.snapshot();
    auto& scene=play_.fires_;
    auto& fences=play_.fences_;
    auto& r=s.region;
    r.fireTime=scene.now_;
    r.fires=scene.buildings_;
    r.embers=scene.embers_;
    r.battles=campaign_.checkpoint();
    for (auto& b:fences.burning_)
        r.burning.push_back({b.cell,std::uint32_t(b.index),b.local,b.at,b.age,b.duration});

    history_.capture(s,scene);
    const auto now=wallSeconds();
    const auto stamp=[&](saves::Region& region) {
        if (region.burningNow()) {
            region.fireSavedAt=now;
            region.summer=scene.summer;
        }
    };
    stamp(s.region);
    for (auto& patch:s.away) stamp(patch.region);

    // Include both sleeping panels streamed out since the previous save
    // and panels whose pose may still be changing near the player.
    auto& dirty=scene.saveDirty_;
    if (std::exchange(recovered_,false))
        for (const auto& cell:scene.changes_) dirty.insert(cell.first);
    dirty.insert(fences.unloadedDamage_.begin(),fences.unloadedDamage_.end());
    fences.unloadedDamage_.clear();
    for (const auto& [id,panels]:fences.cells_)
        if (std::any_of(panels.begin(),panels.end(),[](auto& p){return p.knocked;})) dirty.insert(id);
    const auto& bi=fences.world_.bodies();
    for (auto id:dirty) {
        auto& cell=s.cells.emplace_back();
        if (auto it=scene.changes_.find(id);it!=scene.changes_.end()) cell.damage=it->second;
        else cell.damage.coord={int(std::uint32_t(id>>32)),int(std::uint32_t(id))};
        if (auto it=play_.shotPanes_.find(id);it!=play_.shotPanes_.end())
            for (const auto& [seed,panes]:it->second) if (!panes.empty()) cell.glass.push_back({seed,panes});
        const auto add=[&](const phys::Fences::Fallen& p) {
            auto q=p.rotation;
            cell.panels.push_back({std::uint32_t(p.index),p.rest,phys::toGlm(p.linear),phys::toGlm(p.angular),
                                   phys::fromJoltPos(p.at),{q.GetX(),q.GetY(),q.GetZ(),q.GetW()},p.active});
        };
        if (auto it=fences.fallen_.find(id);it!=fences.fallen_.end())
            for (auto& p:it->second) add(p);
        if (auto it=fences.cells_.find(id);it!=fences.cells_.end())
            for (std::size_t i=0;i<it->second.size();++i) {
                const auto& p=it->second[i];
                if (p.knocked && !p.body.IsInvalid())
                    add({i,p.rest,bi.GetPosition(p.body),bi.GetRotation(p.body),
                         bi.GetLinearVelocity(p.body),bi.GetAngularVelocity(p.body),bi.IsActive(p.body)});
            }
    }
    inFlight_.assign(dirty.begin(),dirty.end());
    dirty.clear();
    pending_=false;
    return s;
}

bool WorldSave::finish() {
    if (!writer_.valid()) return true;
    const bool success=writer_.get();
    history_.saved(success);
    if (success) loaded_=true;
    else {
        auto& dirty=play_.fires_.saveDirty_;
        dirty.insert(inFlight_.begin(),inFlight_.end());
        pending_=true;
    }
    inFlight_.clear();
    return success;
}

void WorldSave::tick(double dt,double sun,bool travelling) {
    if (!enabled_) return;
    daylight_=sun;
    pending_=true;
    if (!started_) {
        started_=true;
        neighbours_=std::async(std::launch::async,[l=location_,frame=play_.plan_.frame()] {
            auto patches=saves::otherFires(l);
            for (auto& p:patches)
                p.caughtUp=fire::History::recover(frame,p.id,p.region,p.cells,sessionStart());
            return patches;
        });
    }
    if (neighbours_.valid() && neighbours_.wait_for(std::chrono::seconds(0))==std::future_status::ready)
        history_.resume(neighbours_.get());
    const auto eye=play_.debugEye_.value_or(play_.focus());
    history_.tick(dt,{eye.x,eye.z},play_.fires_,&play_.fences_,travelling);
    elapsed_+=std::max(0.,dt);
    if (elapsed_<30.) return;
    if (writer_.valid() && writer_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
    finish();
    elapsed_=std::fmod(elapsed_+30.,60.)-30.;
    autosave();
}

void WorldSave::autosave() {
    writer_=std::async(std::launch::async,[l=location_,s=capture(),replace=!loaded_] {
        return saves::write(l,s,replace);
    });
}

// Finish the previous chart's writes before the arrival worker snapshots
// its destination. Polling keeps the loading screen and cancellation live.
WorldSave::Crossing WorldSave::prepareCrossing() {
    if (!enabled_) return Crossing::Ready;
    const auto busy=[](auto& task) {
        return task.valid() && task.wait_for(std::chrono::seconds(0))!=std::future_status::ready;
    };
    if (busy(neighbours_) || busy(writer_) || history_.busy()) return Crossing::Waiting;
    if (neighbours_.valid()) history_.resume(neighbours_.get());
    const bool changed=history_.finish(play_.fires_,&play_.fences_);
    if (!finish()) return Crossing::Error;
    if (!changed) return Crossing::Ready;
    autosave();
    return Crossing::Waiting;
}

bool WorldSave::flush() {
    if (!enabled_) return false;
    if (neighbours_.valid()) history_.resume(neighbours_.get());
    // A worker can deliver its last minute after the autosave took a snapshot.
    if (history_.finish(play_.fires_,&play_.fences_)) pending_=true;
    finish();
    if (!pending_ && (!daylight_ || play_.fires_.saveDirty_.empty())) return true;
    const auto s=capture();
    const bool success=saves::write(location_,s,!loaded_);
    history_.saved(success);
    if (success) loaded_=true;
    else {
        auto& dirty=play_.fires_.saveDirty_;
        dirty.insert(inFlight_.begin(),inFlight_.end());
        pending_=true;
    }
    inFlight_.clear();
    return success;
}
