#include "save_game.hpp"
#include "campaign.hpp"
#include "play.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>

namespace {
std::atomic<unsigned> advancingCount{};
struct Advancing {
    Advancing() { ++advancingCount; }
    ~Advancing() { --advancingCount; }
};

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

bool WorldSave::advancing() { return advancingCount.load(std::memory_order_relaxed)!=0; }

WorldSave::WorldSave(const std::filesystem::path& directory,const town::Plan& plan,Play& play,battle::Campaign& campaign,
                     saves::Read scope,std::optional<glm::dvec2> focus,saves::DamageBudget budget)
    : play_(play),campaign_(campaign),location_(saves::location(directory,plan)),history_(plan.frame(),&plan) {
    sessionStart();
    saves::Snapshot s;
    index_.focus=focus.value_or(plan.startCentre());
    index_.budget=budget;
    const auto result=saves::read(location_,s,scope,&index_);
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
    play_.duty_.restore(std::move(s.record),plan.frame());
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
    to.duty_.restore(from.duty_.snapshot(),to.plan_.frame());
}

void WorldSave::handoff(WorldSave& departing) {
    // The destination still belongs to this chart, so its worker can
    // finish there without holding the player at the loading screen.
    neighbours_=std::move(departing.neighbours_);
    departing.flush();
    transferDamage(departing.play_,play_);
    const auto at=index_.focus;
    index_=std::move(departing.index_);
    incoming_=std::move(departing.incoming_);
    history_=std::move(departing.history_);
    history_.relocate(play_.plan_);
    recovered_=departing.recovered_;
    started_=departing.started_;
    daylight_=departing.daylight_;
    loaded_=departing.loaded_;
    enabled_=enabled_ && departing.enabled_;
    departing.enabled_=false;
    visit(at);
}

bool WorldSave::restore(const town::Plan& plan,saves::Snapshot& s) {
    auto& r=s.region;
    if (!valid(plan,s.cells)) return false;
    // Older streamed saves could contain an empty campaign. Rebind by
    // actual apron coordinates when a new survey reorders airport IDs.
    // If geography changed, retain the newly generated fronts and keep
    // the rest of the save, including mission progress and fire damage.
    if (s.hasCampaign && plan.frame().streaming) {
        s.hasCampaign=r.battles.fronts.size()==campaign_.sites().size();
        const auto& fields=plan.airfields();
        for (auto& front:r.battles.fronts) for (int i=0;i<2;++i) {
            const auto f=std::find_if(fields.begin(),fields.end(),[&](const auto& a){
                return a.military && glm::distance(a.at(0.,a.apronFrom()+24.),front.site.aprons[i])<.01;
            });
            if (f==fields.end()) s.hasCampaign=false;
            else front.site.fields[i]=int(f-fields.begin());
        }
    }
    if (s.hasCampaign && !campaign_.restore(plan,std::move(r.battles))) return false;
    auto& scene=play_.fires_;
    auto& fences=play_.fences_;
    const auto saved=r.fireSavedAt,clock=r.fireTime;
    if (r.burningNow() && saved>0. && saved<sessionStart()) {
        Advancing progress;
        recovered_=fire::History::recover(plan.frame(),location_.region,r,s.cells,sessionStart(),&plan);
    }
    // Cold ash keeps ageing after the last ignition. Only the fire clock
    // advances during the absence, even when there is no simulation left.
    scene.now_=saved>0. ? clock+std::clamp(sessionStart()-saved,0.,7.*86400.) : r.fireTime;
    history_.restore(std::move(r.stands));
    install(s.cells);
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
        region.fireSavedAt=now;
        region.summer=scene.summer;
    };
    stamp(s.region);
    for (auto& patch:s.away) stamp(patch.region);

    // Include both sleeping panels streamed out since the previous save
    // and panels whose pose may still be changing near the player.
    auto& dirty=scene.saveDirty_;
    recovered_=false;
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
    for (auto& cell:s.cells) index_.loaded(cell);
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
    const auto eye=play_.debugEye_.value_or(play_.player_ && !play_.spawnPending_ ?
        glm::dvec3(play_.focus()) : glm::dvec3(index_.focus.x,0.,index_.focus.y));
    history_.tick(dt,{eye.x,eye.z},play_.fires_,&play_.fences_,travelling);
    if (writer_.valid() && writer_.wait_for(std::chrono::seconds(0))==std::future_status::ready) finish();
    maintain({eye.x,eye.z});
    if (!enabled_) return;
    elapsed_+=std::max(0.,dt);
    if (elapsed_<30.) return;
    if (writer_.valid()) return;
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
