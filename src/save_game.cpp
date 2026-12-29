#include "save_game.hpp"
#include "campaign.hpp"
#include "play.hpp"

#include <chrono>
#include <cstdio>

WorldSave::WorldSave(const std::filesystem::path& directory,const town::Plan& plan,Play& play,battle::Campaign& campaign)
    : play_(play),campaign_(campaign),location_(saves::location(directory,plan)) {
    saves::Snapshot s;
    const auto result=saves::read(location_,s);
    if (result==saves::Result::Empty) return;
    if (result==saves::Result::Error || (result==saves::Result::Loaded && !restore(plan,s))) {
        // Preserve the last good save if the file is damaged or unavailable.
        std::fprintf(stderr,"Unreadable world save for seed %llu, region %u. Saving disabled for this visit.\n",
                     static_cast<unsigned long long>(location_.seed),location_.region);
        enabled_=false;
        return;
    }
    loaded_=result==saves::Result::Loaded;
    daylight_=s.clock.daylight;
    play_.steps_=s.clock.steps;
    play_.time_=s.clock.seconds;
}

WorldSave::~WorldSave() { flush(); }

bool WorldSave::restore(const town::Plan& plan,saves::Snapshot& s) {
    auto& r=s.region;
    for (const auto& cell:s.cells) {
        const auto coord=cell.damage.coord;
        if (std::abs(double(coord.x))>plan.bounds().halfCells.x+2. ||
            std::abs(double(coord.z))>plan.bounds().halfCells.y+2.) return false;
        for (const auto& p:cell.panels) if (std::abs(glm::length(p.rotation)-1.f)>.002f) return false;
        for (const auto& w:cell.glass) if (w.panes.size()>gen::kMaxBrokenPanes) return false;
    }
    if (!campaign_.restore(plan,std::move(r.battles))) return false;
    auto& scene=play_.fires_;
    auto& fences=play_.fences_;
    scene.now_=r.fireTime;
    for (auto& cell:s.cells) {
        const auto id=grid::key(cell.damage.coord);
        scene.changes_[id]=std::move(cell.damage);
        scene.dirty_.push_back(id);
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
    auto& scene=play_.fires_;
    auto& fences=play_.fences_;
    auto& r=s.region;
    r.fireTime=scene.now_;
    r.fires=scene.buildings_;
    r.embers=scene.embers_;
    r.battles=campaign_.checkpoint();
    for (auto& b:fences.burning_)
        r.burning.push_back({b.cell,std::uint32_t(b.index),b.local,b.at,b.age,b.duration});

    // Include both sleeping panels streamed out since the previous save
    // and panels whose pose may still be changing near the player.
    auto& dirty=scene.saveDirty_;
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
    elapsed_=0.;
    return s;
}

bool WorldSave::finish() {
    if (!writer_.valid()) return true;
    const bool success=writer_.get();
    if (success) loaded_=true;
    else {
        auto& dirty=play_.fires_.saveDirty_;
        dirty.insert(inFlight_.begin(),inFlight_.end());
        pending_=true;
    }
    inFlight_.clear();
    return success;
}

void WorldSave::tick(double dt,double sun) {
    if (!enabled_) return;
    daylight_=sun;
    pending_=true;
    elapsed_+=std::max(0.,dt);
    if (elapsed_<15.) return;
    if (writer_.valid() && writer_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
    finish();
    writer_=std::async(std::launch::async,[l=location_,s=capture(),replace=!loaded_] {
        return saves::write(l,s,replace);
    });
}

bool WorldSave::flush() {
    if (!enabled_) return false;
    finish();
    if (!pending_ && (!daylight_ || play_.fires_.saveDirty_.empty())) return true;
    const auto s=capture();
    const bool success=saves::write(location_,s,!loaded_);
    if (success) loaded_=true;
    else {
        auto& dirty=play_.fires_.saveDirty_;
        dirty.insert(inFlight_.begin(),inFlight_.end());
        pending_=true;
    }
    inFlight_.clear();
    return success;
}
