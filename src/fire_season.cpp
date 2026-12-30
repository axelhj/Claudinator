#include "fire_history.hpp"
#include "forest_fire.hpp"
#include "gen/colliders.hpp"
#include "gen/vegetation.hpp"
#include "plan.hpp"

#if defined(__APPLE__)
#include <pthread/qos.h>
#endif

namespace fire {
using namespace std::chrono_literals;

double History::distance(const town::RegionFrame& current,glm::dvec2 focus,
                         unsigned region,grid::CellCoord cell) {
    auto delta=grid::cellOrigin(cell)+grid::kCellSize*.5-focus;
    const auto offset=[](unsigned id){return glm::dvec2(id%4,id/4);};
    delta+=(offset(region)-offset(current.id))*town::kChartSpan;
    delta.x=std::remainder(delta.x,4.*town::kChartSpan);
    delta.y=std::remainder(delta.y,2.*town::kChartSpan);
    return glm::length(delta);
}

History::Batch History::Work::run() {
#if defined(__APPLE__)
    pthread_set_qos_class_self_np(QOS_CLASS_UTILITY,0);
#endif
    // A single worker, so elapsed time also bounds CPU time. Allow headroom
    // for the last vegetation query, result delivery and releasing snapshots.
    const auto start=Clock::now();
    end=start+1750ms;
    auto it=pages.lower_bound(cursor);
    auto& stats=result.stats;
    for (auto count=pages.size();count;--count) {
        if (it==pages.end()) it=pages.begin();
        const auto& [key,ref]=*it;
        result.cursor=key;
        if (Clock::now()>=end) { stats.limited=true; break; }
        ++it;
        const double range=distance(frame,focus,key.first,ref->state.damage.coord);
        if (range>kRange || ref->settled() || now[key.first]<=ref->time) continue;
        if (!advance(key,ref,range<=kDetail)) { stats.limited=true; break; }
        ++stats.processed;
        if (range<=kDetail) ++stats.detailed;
    }
    if (!stats.limited) result.cursor={};
    stats.seconds=std::chrono::duration<double>(Clock::now()-start).count();
    return std::move(result);
}

bool History::Work::advance(const Key& key,const Ref& page,bool detailed) {
    const auto to=now[key.first];
    Step step{key,page,std::make_shared<Page>(*page),{}};
    auto& p=*step.after;
    const auto c=p.state.damage.coord;
    if (!p.houses.empty() || !p.panels.empty()) {
        Scene sim;
        sim.now_=p.time;
        sim.changes_[key.second]=std::move(p.state.damage);
        sim.buildings_=std::move(p.houses);
        // Old saves may have had a second fire queued when a roof fell.
        std::erase_if(sim.buildings_,[&](const Building& b) {
            const auto* s=sim.state(c,b.view.seed);
            return !s || b.slot>s->extra.size() || (s->ruined() && b.collapse<0.);
        });
        std::erase_if(p.panels,[&](saves::BurningPanel& panel) {
            panel.age+=float(to-p.time);
            if (panel.age<panel.duration) return false;
            sim.burnFence(c,panel.local);
            return true;
        });
        // Use the ordinary vent, roof, wall and floor transitions without
        // allocating visible effects or querying physics in another thread.
        fx::Particles unused;
        std::vector<fx::Source> out;
        sim.update(to-p.time,{1.e10,0.,0.},unused,out);
        sim.now_+=60.;
        sim.land({},nullptr);
        step.changed=!sim.saveDirty_.empty();
        p.houses=std::move(sim.buildings_);
        p.state.damage=std::move(sim.changes_.at(key.second));
    }
    if (!p.embers.empty() && !trees(step,to,detailed)) return false;
    p.time=to;
    result.steps.push_back(std::move(step));
    return true;
}

History::Roots History::Work::stand(unsigned region,grid::CellCoord c,bool generate) {
    const Key key{region,grid::key(c)};
    if (const auto it=roots.find(key);it!=roots.end()) return it->second;
    if (const auto it=result.generated.find(key);it!=result.generated.end()) return it->second;
    if (!generate || !plan || region!=frame.id || !plan->bounds().contains(c) ||
        room<4096 || Clock::now()+100ms>=end) return {};
    auto stand=std::make_shared<std::vector<Trunk>>(gen::treeTrunks(gen::plantCell(*plan,c,1)));
    const auto cost=128+stand->capacity()*sizeof(Trunk);
    if (cost>room) return {};
    room-=cost;
    result.generated.emplace(key,stand);
    return stand;
}

bool History::Work::trees(Step& step,double to,bool detailed) {
    auto& page=*step.after;
    const auto id=step.key.first;
    const auto here=page.state.damage.coord;
    const auto* land=plan && frame.id==id ? &plan->island() : nullptr;
    auto& embers=page.embers;
    std::unordered_set<std::uint64_t> occupied;
    for (const auto& e:embers) occupied.insert(rootKey(e.tree));
    for (const auto& snag:page.state.damage.trees) occupied.insert(rootKey({here,snag}));
    const auto keyFor=[&](glm::vec3 base){return rootKey({here,{base,0,0}});};
    for (const auto& cut:page.state.damage.uprooted) occupied.insert(keyFor(cut));

    // Newly lit crowns inside the cell may have had time to catch again
    // during this minute. Transfer across the edge on delivery, when the
    // destination's latest damage and ownership are known.
    for (std::size_t i=0;i<embers.size();++i) {
        if (Clock::now()+100ms>=end) return false;
        auto e=embers[i];
        const auto root=e.tree.at();
        burnTree(e,to,summer,[&](Transfer mode) {
            const double reach=transferRadius(mode);
            auto lo=grid::cellAt(root.x-reach,root.z-reach),hi=grid::cellAt(root.x+reach,root.z+reach);
            for (int j=lo.z;j<=hi.z;++j) for (int x=lo.x;x<=hi.x;++x) {
                const grid::CellCoord c{x,j};
                // Distant fronts use cached neighbouring stands, including
                // those saved before leaving another island.
                const auto trees=stand(id,c,detailed || c==here);
                if (!trees) continue;
                const auto q=glm::dvec2(root.x,root.z)-grid::cellOrigin(c);
                neighbours[{id,grid::key(c)}].each(*trees,q,reach,double(result.steps.size()),[&](const Trunk& t) {
                    if (!inEnvelope(q,e.tree.trunk.crown,t,mode)) return false;
                    const Tree target{c,t};
                    const auto key=rootKey(target);
                    if (occupied.contains(key)) return true;
                    if (!transfers(e.tree,target,mode,land)) return false;
                    occupied.insert(key);
                    Ember next{target,e.start+transferAge(mode)};
                    if (c==here) embers.push_back(next);
                    else step.spots.push_back(next);
                    return true;
                });
            }
        },[&] {
            page.state.damage.trees.push_back(e.tree.trunk);
            step.changed=true;
        });
        embers[i].next=e.next;
    }
    std::erase_if(embers,[&](const auto& e){return to-e.start>=kEmberLife;});
    return true;
}

} // namespace fire
