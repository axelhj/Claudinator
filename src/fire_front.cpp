#include "fire_front.hpp"
#include "fire_history.hpp"
#include "forest_fire.hpp"
#include "gen/colliders.hpp"
#include "gen/forest.hpp"
#include "gen/vegetation.hpp"
#include "plan.hpp"
#include "planning_batch.hpp"
#include "province_survey.hpp"

#include <bit>
#include <utility>

namespace fire {
namespace {
using Point=glm::dvec2;

Point centre(Point origin,unsigned patch) {
    return origin+(Point(patch%8,patch/8)+.5)*double(Cell::pitch);
}

// Clear the squares touching a wide roadway. This also handles long
// diagonal sections whose endpoints lie outside the current cell.
void firebreaks(const town::Plan& plan,Front::Block& b) {
    const auto o=grid::cellOrigin(b.cell);
    const auto roads=plan.roadsNear(b.cell,32.);
    for (const auto& ref:roads.roads) {
        const auto& road=*ref.road;
        if (road.width<12. || road.layer!=0) continue;
        const auto radius=road.halfCorridor()+Cell::pitch*.5;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1],z=road.pts[k];
            const auto lo=glm::min(a,z)-radius,hi=glm::max(a,z)+radius;
            if (lo.x>o.x+grid::kCellSize || lo.y>o.y+grid::kCellSize || hi.x<o.x || hi.y<o.y) continue;
            const auto v=z-a;
            const auto d=std::max(1.e-9,glm::dot(v,v));
            for (unsigned i=0;i<64;++i) {
                if (!b.fuel[i]) continue;
                auto q=centre(o,i)-a;
                q-=v*std::clamp(glm::dot(q,v)/d,0.,1.);
                if (glm::dot(q,q)<=radius*radius) b.fuel[i]=0;
            }
        }
    }
}

void sample(const town::Plan& plan,Front::Block& b,const Cell* damage) {
    if (!plan.bounds().contains(b.cell)) return;
    const auto o=grid::cellOrigin(b.cell);
    if (!town::province::covers(plan.frame(),o+grid::kCellSize*.5,grid::kCellSize)) return;
    std::array<unsigned,64> old{};
    if (damage) for (const auto& t:damage->trees) ++old[Cell::patch(t.base)];
    bool any=false;
    for (unsigned i=0;i<64;++i) {
        if (damage && ((damage->burntPatches>>i)&1u)) continue;
        if (old[i]>=4 && b.reached[i].at!=0) continue;
        const auto p=centre(o,i);
        if (plan.waterReserved(p,Cell::pitch*.5)) continue;
        const float density=gen::canopyAt(plan,p).density;
        if (density<.20f) continue;
        b.fuel[i]=std::uint8_t(std::min(255.f,density*255.f));
        any=true;
    }
    if (any) firebreaks(plan,b);
}

// At the still-burning edge reconstruct the actual stand immediately.
// The interior only needs one bit per patch until geometry is requested.
struct Edge {
    const Front::Block* block;
    std::uint64_t mask;
    Cell* damage;
    std::vector<Ember>* live;

    void ignite(const town::Plan& plan,double start,int through) const {
        const auto c=block->cell;
        const auto roots=gen::fireRoots(gen::plantCell(plan,c,1));
        std::unordered_set<std::uint64_t> seen;
        for (const auto& t:damage->trees) seen.insert(rootKey({c,t}));
        for (const auto& p:damage->uprooted) seen.insert(rootKey({c,{p,0,0}}));
        for (const auto& t:roots) {
            const auto i=Cell::patch(t.base);
            if (!((mask>>i)&1u)) continue;
            const auto key=rootKey({c,t});
            if (!seen.insert(key).second) continue;
            const auto a=block->reached[i];
            const int when=std::min({int(a.at)+int(key%104),through,int(a.expiry)-int(kSnagAge)});
            Ember e{{c,t},start+when,0,unsigned(kWildfireLife+when-a.expiry)};
            burnTree(e,start+through,true,[](auto){},[&] {
                if (t.shrub()) damage->uprooted.push_back(t.base);
                else damage->charTree(t,e.start+kSnagAge);
            });
            if (through-when<e.lifetime()) live->push_back(e);
        }
    }
};
}

// Only pool active trees that might share a front. A lone burning
// trunk elsewhere on the chart must still follow its saved neighbours.
// One empty 16 km sector separates even two full five-hour fronts.
void History::advanceForests(Work& pass,double from,double until) {
    using Sector=std::pair<int,int>;
    std::map<Sector,Index> sectors;
    for (const auto& [key,ref]:pass.pages) {
        const auto c=ref->state.damage.coord;
        sectors[{c.x>>6,c.z>>6}].emplace(key,ref);
    }
    while (!sectors.empty()) {
        Index linked;
        std::vector<Sector> pending;
        const auto visit=[&](Sector at) {
            auto bucket=sectors.extract(at);
            if (!bucket) return;
            linked.merge(bucket.mapped());
            pending.push_back(at);
        };
        visit(sectors.begin()->first);
        while (!pending.empty()) {
            auto [x,z]=pending.back();
            pending.pop_back();
            for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) visit({x+i,z+j});
        }
        if (linked.size()<4) continue;
        const auto& [first,ref]=*linked.begin();
        const auto* area=pass.sourceFor(first.first,ref->state.damage.coord,6500.);
        if (area && advanceFront(*area,linked,from,until))
            for (const auto& [key,page]:linked) pass.pages.erase(key);
    }
}

bool History::advanceFront(const town::Plan& plan,const Index& active,double from,double until) {
    const auto id=plan.frame().id;
    const int through=int(until-from);
    Front front(through);
    std::size_t seeds=0;
    for (const auto& [key,ref]:active) {
        const auto c=ref->state.damage.coord;
        if (key.first!=id || !ref->houses.empty() || !ref->panels.empty() ||
            !town::province::covers(plan.frame(),grid::cellOrigin(c)+grid::kCellSize*.5,6500.)) return false;
        for (const auto& e:ref->embers) {
            if ((e.next&3u)>=2 || e.tree.trunk.shrub()) continue;
            const int expiry=int(std::clamp(e.start+e.remaining()-from,0.,kWildfireLife));
            if (expiry<kSnagAge) continue;
            front.ignite({c,Cell::patch(e.tree.trunk.base)},expiry);
            ++seeds;
        }
    }
    if (seeds<256) return false;
    const auto& pages=std::as_const(pages_);
    const bool complete=front.spread([&](const std::vector<Front::Block*>& fresh) {
        town::planBatch<2,1>(fresh.size(),[&](std::size_t i) {
            auto& b=*fresh[i];
            const auto prior=pages.find({id,grid::key(b.cell)});
            sample(plan,b,prior==pages.end() ? nullptr : &prior->second->state.damage);
        });
    });
    if (!complete) return false;
    std::size_t area=0;
    for (const auto& [key,b]:front.blocks()) area+=std::popcount(b.burnt);
    if (area<64) return false;

    Group updated;
    auto page=[&](grid::CellCoord c) -> Page& {
        const auto key=grid::key(c);
        auto& next=updated[key];
        if (!next) {
            auto it=pages_.find({id,key});
            next=it==pages_.end() ? std::make_shared<Page>() : std::make_shared<Page>(*it->second);
            next->state.damage.coord=c;
            next->time=until;
            next->embers.clear();
            next->state.modified=true;
        }
        return *next;
    };
    for (auto& [key,ref]:active) {
        auto& d=page(ref->state.damage.coord).state.damage;
        for (auto& e:ref->embers) if ((e.next&3u)<2) {
            if (e.tree.trunk.shrub()) d.uprooted.push_back(e.tree.trunk.base);
            else d.charTree(e.tree.trunk,e.start+kSnagAge);
        }
    }
    std::vector<Edge> edges;
    for (const auto& [key,b]:front.blocks()) {
        if (!b.burnt) continue;
        auto& current=page(b.cell);
        auto& d=current.state.damage;
        std::uint64_t edge=0;
        for (unsigned i=0;i<64;++i) {
            if (!((b.burnt>>i)&1u)) continue;
            const auto a=b.reached[i];
            if (a.expiry>through && through-a.at<kEmberLife+104.) {
                edge|=std::uint64_t(1)<<i;
            } else {
                d.burntPatches|=std::uint64_t(1)<<i;
                d.noteBurn(from+a.at+kSnagAge);
            }
        }
        if (edge) edges.push_back({&b,edge,&d,&current.embers});
    }
    town::planBatch<1,1>(edges.size(),[&](auto i){edges[i].ignite(plan,from,through);});
    for (auto& [key,ref]:updated) set({id,key},std::move(ref));
    return true;
}

}
