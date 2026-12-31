#include "fire_history.hpp"
#include "forest_fire.hpp"
#include "tree_fire.hpp"
#include "gen/colliders.hpp"
#include "gen/vegetation.hpp"
#include "plan.hpp"
#include "planning_batch.hpp"
#include "province_survey.hpp"

#if defined(__APPLE__)
#include <pthread/qos.h>
#endif

namespace fire {
using namespace std::chrono_literals;

double History::distance(const town::RegionFrame& current,glm::dvec2 focus,
                         unsigned region,grid::CellCoord cell) {
    auto delta=grid::cellOrigin(cell)+grid::kCellSize*.5-focus;
    delta+=glm::dvec2(town::chartIndex(region)-town::chartIndex(current.id))*town::kChartSpan;
    const auto period=town::kChartSide*town::kChartSpan;
    delta.x=std::remainder(delta.x,period);
    delta.y=std::remainder(delta.y,period);
    return glm::length(delta);
}

History::Batch History::Work::run() {
#if defined(__APPLE__)
    if (!ahead) pthread_set_qos_class_self_np(QOS_CLASS_UTILITY,0);
#endif
    const auto start=Clock::now();
    end=ahead ? Clock::time_point::max() : start+1750ms;
    if (ahead) warmStands();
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
        fx::Particles unused;
        std::vector<fx::Source> out;
        sim.update(to-p.time,{1.e10,0.,0.},unused,out);
        for (auto at:sim.takeBottleBlasts()) {
            double when=to;
            for (const auto& b:page->houses)
                if (b.bottleDelay && b.world(b.bottle)==at) when=std::min(when,b.start+b.bottleDelay);
            cookoff(step,at,when);
        }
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

// Reconstruct only durable ignitions. The original page must still win
// the merge before any neighbour receives heat from a bottle.
void History::Work::cookoff(Step& step,glm::dvec3 at,double when) {
    constexpr float radius=4.f;
    const auto id=step.key.first;
    const auto here=grid::cellAt(at.x,at.z);
    const auto* source=sourceFor(id,here);
    Scene heat;
    heat.now_=when;
    const TreeFlame flame{{},radius,0.};
    for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
        const grid::CellCoord c{here.x+i,here.z+j};
        const auto o=grid::cellOrigin(c);
        const auto q=glm::dvec2(at.x,at.z)-o;
        if (glm::distance(q,glm::clamp(q,glm::dvec2(0.),glm::dvec2(grid::kCellSize)))>radius+8.) continue;
        if (const auto grove=stand(id,c,source)) for (const auto& t:*grove) {
            const Tree tree{c,t};
            if (flame.contact(at-tree.at(),t)) step.spots.push_back({tree,when});
        }
        if (!source || !source->bounds().contains(c)) continue;
        const auto fuel=gen::cellColliders(*source,c);
        for (const auto& b:fuel.buildings) if (!b.fuel && at.y>=b.footing-radius)
            heat.impact(b,c,{at.x,at.z},radius,false,radius,at.y);
        unsigned index=0;
        for (const auto* group:{&fuel.panels,&fuel.hedges}) for (const auto& f:*group) {
            const glm::vec2 along(f.b.x-f.a.x,f.b.z-f.a.z);
            const float length=glm::length(along);
            if (length<.2f) continue;
            const auto slot=index++;
            if (!gen::flammable(f.style)) continue;
            const auto mid=f.midpoint();
            const auto centre=glm::dvec3(o.x+mid.x,(f.a.y+f.b.y+f.height)*.5+(f.solid ? -.2 : .04),o.y+mid.y);
            const auto delta=glm::vec2(q)-mid;
            const auto axis=along/length;
            const glm::vec3 local(glm::dot(delta,axis),at.y-centre.y,glm::dot(delta,glm::vec2(-axis.y,axis.x)));
            const glm::vec3 half(length*.5f,f.height*.5f+(f.solid?.2f:0.f),f.width*.5f);
            if (glm::distance(local,glm::clamp(local,-half,half))<=radius)
                step.panels.push_back({c,slot,mid,centre,float(now[id]-when),f.solid ? 12.f : 18.f});
        }
    }
    for (auto& b:heat.buildings_) step.ignitions.push_back(std::move(b));
}

// The front may reach a neighbouring stand via several new ignitions
// within a minute. Prepare nearby cells together, then publish only stands
// requested by the normal simulation, in its original order.
void History::Work::warmStands() {
    if ((!plan && !frame.streaming) || pages.size()<2 || room<(32u<<20)) return;
    std::map<Key,grid::CellCoord> pending;
    const town::Plan* source=nullptr;
    const auto id=pages.begin()->first.first;
    for (const auto& [key,ref]:pages) {
        if (key.first!=id || ref->embers.empty() || now[id]<=ref->time) continue;
        const auto here=ref->state.damage.coord;
        if (!source) source=sourceFor(id,here);
        if (!source || !town::province::covers(source->frame(),grid::cellOrigin(here)+grid::kCellSize*.5,grid::kCellSize)) continue;
        glm::vec2 lo(grid::kCellSize),hi(0.f);
        for (const auto& e:ref->embers) {
            const auto p=e.tree.trunk.base;
            lo=glm::min(lo,glm::vec2(p.x,p.z));
            hi=glm::max(hi,glm::vec2(p.x,p.z));
        }
        constexpr float radius=40.f;
        for (int j=lo.y<radius ? -1 : 0;j<=int(hi.y+radius>=grid::kCellSize);++j)
            for (int i=lo.x<radius ? -1 : 0;i<=int(hi.x+radius>=grid::kCellSize);++i) {
                const grid::CellCoord c{here.x+i,here.z+j};
                const Key k{id,grid::key(c)};
                if (source->bounds().contains(c) && !roots.contains(k)) pending.emplace(k,c);
            }
        if (pending.size()>=128) break;
    }
    std::erase_if(*ahead,[&](const auto& e){return !pending.contains(e.first);});
    std::vector<grid::CellCoord> cells;
    for (auto& [k,c]:pending) if (!ahead->contains(k)) cells.push_back(c);
    if (cells.size()<2) return;
    std::vector<Roots> stands(cells.size());
    town::planBatch<1,1>(cells.size(),[&](std::size_t i) {
        stands[i]=std::make_shared<std::vector<Trunk>>(gen::fireRoots(gen::plantCell(*source,cells[i],1)));
    });
    for (std::size_t i=0;i<cells.size();++i)
        ahead->emplace(Key{id,grid::key(cells[i])},std::move(stands[i]));
}

// The chart-wide damage index outlives the detailed tiles around the
// player. Resolve the land at the fire, including bordering road networks,
// before using its height, water or planted roots. One worker owns the cache.
const town::Plan* History::Work::sourceFor(unsigned id,grid::CellCoord cell,double margin) {
    if (id>=town::kRegionCount || !frame.bounds.contains(cell)) return nullptr;
    if (!frame.streaming) return plan && id==frame.id ? plan : nullptr;
    const auto point=grid::cellOrigin(cell)+grid::kCellSize*.5;
    if (plan && id==frame.id && town::province::covers(frame,point,margin)) return plan;
    for (auto& saved:*regions) {
        if (id==saved->frame().id && town::province::covers(saved->frame(),point,margin)) return saved.get();
    }
    const auto chart=id==frame.id ? frame : town::planet(frame.worldSeed)[id];
    auto area=std::make_shared<const town::Plan>(town::province::around(chart,point));
    if (regions->size()>=3) regions->erase(regions->begin());
    return regions->emplace_back(std::move(area)).get();
}

// Resolve at least one active page per slice. Under load a cold
// province and its first stand can consume the whole slice on their
// own. The elapsed time still includes that work. Later pages can yield
// and resume with the newly cached geography on the following pass.
bool History::Work::yieldPage() const {
    return !result.steps.empty() && Clock::now()+100ms>=end;
}

History::Roots History::Work::stand(unsigned region,grid::CellCoord c,const town::Plan* source) {
    const Key key{region,grid::key(c)};
    if (const auto it=roots.find(key);it!=roots.end()) return it->second;
    if (const auto it=result.generated.find(key);it!=result.generated.end()) return it->second;
    if (!source || !source->bounds().contains(c) ||
        room<4096 || yieldPage()) return {};
    Roots stand;
    if (ahead) {
        auto slot=ahead->extract(key);
        if (slot) stand=std::move(slot.mapped());
    }
    if (!stand) stand=std::make_shared<std::vector<Trunk>>(gen::fireRoots(gen::plantCell(*source,c,1)));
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
    const auto* source=sourceFor(id,here);
    const auto* land=source ? &source->island() : nullptr;
    auto& embers=page.embers;
    std::unordered_set<std::uint64_t> occupied;
    occupied.reserve(embers.size()+page.state.damage.trees.size()+page.state.damage.uprooted.size());
    for (const auto& e:embers) occupied.insert(rootKey(e.tree));
    for (const auto& snag:page.state.damage.trees) occupied.insert(rootKey({here,snag}));
    const auto keyFor=[&](glm::vec3 base){return rootKey({here,{base,0,0}});};
    for (const auto& cut:page.state.damage.uprooted) occupied.insert(keyFor(cut));

    for (std::size_t i=0;i<embers.size();++i) {
        if (yieldPage()) return false;
        auto e=embers[i];
        const auto root=e.tree.at();
        burnTree(e,to,summer,[&](Transfer mode) {
            const double reach=transferRadius(mode);
            auto lo=grid::cellAt(root.x-reach,root.z-reach),hi=grid::cellAt(root.x+reach,root.z+reach);
            for (int j=lo.z;j<=hi.z;++j) for (int x=lo.x;x<=hi.x;++x) {
                const grid::CellCoord c{x,j};
                const auto trees=stand(id,c,detailed || frame.streaming || ahead || c==here ? source : nullptr);
                if (!trees) continue;
                const auto q=glm::dvec2(root.x,root.z)-grid::cellOrigin(c);
                neighbours[{id,grid::key(c)}].each(*trees,q,reach,double(result.steps.size()),[&](const Trunk& t) {
                    if (!inEnvelope(q,e.tree.trunk.crown,t,mode)) return false;
                    const Tree target{c,t};
                    const auto key=rootKey(target);
                    if (occupied.contains(key) || (c==here && page.state.damage.scorched(t.base))) return true;
                    if (!transfers(e.tree,target,mode,land)) return false;
                    const auto next=propagate(e,target,mode);
                    if (!next) return false;
                    occupied.insert(key);
                    if (c==here) embers.push_back(*next);
                    else step.spots.push_back(*next);
                    return true;
                });
            }
        },[&] {
            if (e.tree.trunk.shrub()) page.state.damage.uprooted.push_back(e.tree.trunk.base);
            else page.state.damage.charTree(e.tree.trunk,e.start+kSnagAge);
            step.changed=true;
        });
        // The last transfer may have hit the time guard in stand().
        // Retry the whole page with its cached roots, never publish a
        // spent ignition whose neighbouring stand was skipped.
        if (yieldPage()) return false;
        embers[i].next=e.next;
    }
    std::erase_if(embers,[&](const auto& e){return to-e.start>=e.lifetime();});
    return true;
}

}
