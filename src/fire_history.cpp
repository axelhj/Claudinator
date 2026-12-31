#include "fire_history.hpp"
#include "plan.hpp"
#include "forest_fire.hpp"

#include <algorithm>

namespace fire {

void History::relocate(const town::Plan& plan) {
    plan_=&plan;
    frame_=plan.frame();
}

bool History::busy() const {
    return running_.valid() && running_.wait_for(std::chrono::seconds(0))!=std::future_status::ready;
}

void History::tick(double dt,glm::dvec2 focus,Scene& scene,phys::Fences* fences,bool defer) {
    focus_=focus;
    elapsed_+=std::max(0.,dt);
    sync_-=dt;
    for (auto& r:remote_) r.clock+=std::max(0.,dt);
    const bool ready=running_.valid() && !busy();
    if (sync_<=0. || ready || (!defer && elapsed_>=kPeriod)) {
        sync(scene,fences);
        sync_=.25;
    }
    if (ready) merge(running_.get(),&scene);
    if (defer || elapsed_<kPeriod || running_.valid()) return;
    elapsed_=std::fmod(elapsed_,kPeriod);
    if (pages_.empty()) return;
    std::array<double,town::kRegionCount> now;
    for (unsigned i=0;i<now.size();++i) now[i]=remote_[i].clock;
    now[frame_.id]=scene.seconds();
    Work task{pages_,roots_,plan_,frame_,now,focus_,cursor_,scene.summer,kMemory-std::min(bytes_,kMemory),{},{}};
    task.regions=regions_;
    running_=std::async(std::launch::async,[task=std::move(task)]() mutable {return task.run();});
}

bool History::finish(Scene& scene,phys::Fences* fences) {
    if (running_.valid()) {
        sync(scene,fences);
        merge(running_.get(),&scene);
        return true;
    }
    return std::any_of(remote_.begin(),remote_.end(),[](const Remote& r){ return r.dirty; });
}

void History::merge(Batch batch,Scene* scene) {
    const auto cycles=stats_.cycles;
    stats_=batch.stats;
    stats_.cycles=cycles+1;
    cursor_=batch.cursor;
    for (auto& step:batch.steps) {
        const auto key=step.key;
        const auto it=pages_.find(key);
        if (it==pages_.end() || it->second!=step.before) {
            ++stats_.discarded;
            step.spots.clear();
            continue;
        }
        auto& next=*step.after;
        if (step.changed) next.state.modified=true;
        if (scene && key.first==frame_.id) {
            if (step.changed) {
                const auto& d=next.state.damage;
                scene->edit(d.coord)=d;
                scene->touched_.erase(key.second);
                ++scene->revision_;
            }
            if (next.settled()) { set(key,{}); continue; }
        } else remote_[key.first].dirty=true;
        set(key,step.after);
    }
    distribute(batch.steps,scene);
    for (auto& [key,roots]:batch.generated) remember(key,std::move(roots));
    // Catch-up can cross many cells before play resumes. A saved stand
    // several minutes ahead may be the only tree data for a remote chart.
    if (scene) {
        prune();
        scene->indexed_=!pages_.empty();
    }
}

void History::distribute(const std::vector<Step>& steps,Scene* scene) {
    std::map<Key,std::shared_ptr<Page>> arrivals;
    for (const auto& step:steps) for (const auto& e:step.spots) {
        const auto c=e.tree.cell;
        const auto id=step.key.first;
        const Key key{id,grid::key(c)};
        if (scene && id==frame_.id && close(c,*scene)) {
            const auto prior=scene->embers_.size();
            scene->kindle(e);
            if (prior!=scene->embers_.size()) ++stats_.spots;
            continue;
        }
        if (bytes_>=kMemory) continue;
        auto& p=arrivals[key];
        if (!p) {
            if (auto it=pages_.find(key);it!=pages_.end()) p=std::make_shared<Page>(*it->second);
            else {
                p=std::make_shared<Page>();
                p->time=step.after->time;
                p->state.damage.coord=c;
                if (scene && id==frame_.id) if (auto* d=scene->changes(c)) p->state.damage=*d;
            }
        }
        const auto& d=p->state.damage;
        if (d.missing(e.tree.trunk.base) || d.scorched(e.tree.trunk.base) ||
            std::any_of(d.trees.begin(),d.trees.end(),[&](auto& t){return t.base==e.tree.trunk.base;}) ||
            std::any_of(p->embers.begin(),p->embers.end(),[&](auto& t){return t.tree.trunk.base==e.tree.trunk.base;})) continue;
        p->embers.push_back(e);
        ++stats_.spots;
    }
    for (auto& [key,p]:arrivals) if (!p->settled()) set(key,std::move(p));
}

// Replay the same minute steps on the loading worker. A missing timestamp
// predates offline progression. Running a clock backwards cannot relight a fire.
bool History::recover(const town::RegionFrame& frame,unsigned id,saves::Region& r,
                      std::vector<saves::Cell>& cells,double until,const town::Plan* plan) {
    if (!r.burningNow() || r.fireSavedAt<=0. || until<=r.fireSavedAt || id>=town::kRegionCount) return false;
    const auto target=r.fireTime+std::min(kWildfireLife,until-r.fireSavedAt);
    History work(frame,plan);
    auto group=index(r,cells);
    for (auto& [key,p]:group) work.set({id,key},std::move(p));
    for (auto& s:r.stands)
        work.remember({id,grid::key(s.cell)},std::make_shared<std::vector<Trunk>>(std::move(s.roots)));
    std::array<double,town::kRegionCount> now{};
    now[id]=r.fireTime;
    Index burning;
    Stands ahead;
    for (const auto& [key,p]:work.pages_) if (!p->settled()) burning.emplace(key,p);
    double nextSurvey=now[id];
    while (now[id]<target && !burning.empty()) {
        const auto start=now[id];
        now[id]=std::min(target,now[id]+kPeriod);
        const auto centre=grid::cellOrigin(burning.begin()->second->state.damage.coord);
        Work pass{std::move(burning),std::move(work.roots_),plan,frame,now,centre,{},r.summer,
                  kMemory-std::min(work.bytes_,kMemory),{},{}};
        pass.ahead=&ahead;
        pass.regions=work.regions_;
        // Preserve the initial individual ignitions. A large summer
        // wildfire with hours still to run can cross thousands of cells.
        if (frame.streaming && r.summer && target-start>=3600. && start>=nextSurvey && pass.pages.size()>=4) {
            nextSurvey=start+300.;
            const auto c=pass.pages.begin()->second->state.damage.coord;
            const auto* area=pass.sourceFor(id,c);
            if (area && work.advanceFront(*area,pass.pages,start,target)) {
                work.roots_=std::move(pass.roots);
                break;
            }
        }
        auto batch=pass.run();
        work.roots_=std::move(pass.roots);
        // Only burning cells and the neighbours they ignited can be
        // active next minute. Do not rescan every saved damage record.
        burning.clear();
        for (const auto& step:batch.steps) {
            if (!step.after->settled()) burning.try_emplace(step.key);
            for (const auto& spot:step.spots) burning.try_emplace(Key{id,grid::key(spot.tree.cell)});
        }
        work.merge(std::move(batch),nullptr);
        for (auto& [key,ref]:burning) {
            const auto page=work.pages_.find(key);
            if (page!=work.pages_.end() && !page->second->settled()) ref=page->second;
        }
        std::erase_if(burning,[](const auto& entry){return !entry.second;});
    }
    work.prune();
    cells.clear();
    r.embers.clear();
    r.fires.clear();
    r.burning.clear();
    r.stands.clear();
    r.fireTime=target;
    r.fireSavedAt=until;
    for (const auto& [key,p]:work.pages_) {
        cells.push_back(p->state);
        r.embers.insert(r.embers.end(),p->embers.begin(),p->embers.end());
        r.fires.insert(r.fires.end(),p->houses.begin(),p->houses.end());
        r.burning.insert(r.burning.end(),p->panels.begin(),p->panels.end());
    }
    for (const auto& [key,roots]:work.roots_) {
        const grid::CellCoord c{int(std::uint32_t(key.second>>32)),int(std::uint32_t(key.second))};
        if (!roots->empty()) r.stands.push_back({c,*roots});
    }
    return true;
}

void History::capture(saves::Snapshot& snapshot,const Scene& scene) {
    std::array<saves::Patch*,town::kRegionCount> patches{};
    snapshot.away.reserve(town::kRegionCount);
    for (unsigned i=0;i<remote_.size();++i) {
        auto& r=remote_[i];
        if (!r.dirty || i==frame_.id) continue;
        auto& p=snapshot.away.emplace_back();
        p.id=i;
        p.fingerprint=r.layout;
        p.region.battles=r.battles;
        p.region.fireTime=r.clock;
        patches[i]=&p;
        r.writing=true;
        r.dirty=false;
    }
    for (const auto& [key,p]:pages_) {
        const auto id=key.first;
        if (id!=frame_.id && !patches[id]) continue;
        auto& r=id==frame_.id ? snapshot.region : patches[id]->region;
        r.fires.insert(r.fires.end(),p->houses.begin(),p->houses.end());
        r.embers.insert(r.embers.end(),p->embers.begin(),p->embers.end());
        r.burning.insert(r.burning.end(),p->panels.begin(),p->panels.end());
        if (id!=frame_.id) patches[id]->cells.push_back(p->state);
    }
    auto keep=[](saves::Region& r,std::uint64_t id,const std::vector<Trunk>& roots) {
        if (!roots.empty() && !r.embers.empty())
            r.stands.push_back({{int(std::uint32_t(id>>32)),int(std::uint32_t(id))},roots});
    };
    for (auto& [key,roots]:roots_) {
        if (key.first==frame_.id) keep(snapshot.region,key.second,*roots);
        else if (auto* p=patches[key.first]) keep(p->region,key.second,*roots);
    }
    if (!scene.embers().empty()) for (auto& [key,grove]:scene.groves_)
        if (!roots_.contains({frame_.id,key})) keep(snapshot.region,key,grove.roots);
}

void History::saved(bool success) {
    for (unsigned i=0;i<remote_.size();++i) {
        auto& r=remote_[i];
        if (!std::exchange(r.writing,false)) continue;
        if (!success) { r.dirty=true; continue; }
        if (r.dirty) continue;
        if (frame_.streaming) {
            auto it=pages_.lower_bound({i,0});
            for (;it!=pages_.end() && it->first.first==i && it->second->embers.empty();++it) {}
            if (it!=pages_.end() && it->first.first==i) continue;
        }
        // A settled foreign record can be dropped after the transaction.
        // Keep the neighbouring burnt trees while the same front is live.
        for (auto it=pages_.lower_bound({i,0});it!=pages_.end() && it->first.first==i;) {
            auto here=it++;
            if (here->second->settled() && !roots_.contains(here->first)) set(here->first,{});
        }
    }
}

}
