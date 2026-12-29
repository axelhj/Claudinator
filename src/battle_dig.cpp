#include "battlefield.hpp"

#include "gen/cell.hpp"
#include "parking_sites.hpp"
#include "play.hpp"

#include <algorithm>
#include <cmath>

namespace battle {
namespace {

// Only clear lightweight buildings. Shift the trench around a permanent
// frame instead of cutting a tunnel through its foundation.
bool hitsFrame(const town::Plan& plan,const Dugout& dugout,Point c) {
    const auto near=grid::cellAt(c.x,c.y);
    for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
        const grid::CellCoord cell{near.x+i,near.z+j};
        const auto o=grid::cellOrigin(cell),q=c-o;
        if (!plan.bounds().contains(cell) ||
            glm::distance(q,glm::clamp(q,Point(0),Point(grid::kCellSize)))>80.) continue;
        for (const auto& p:gen::planCell(plan,cell)) {
            const auto offset=p.footprint.centre();
            const Point f(p.forward),r(f.y,-f.x);
            const auto centre=o+Point(p.centre)+f*double(offset.y)+r*double(offset.x);
            if (!dugout.intersects(centre,f,Point(p.footprint.size())*.5)) continue;
            if (fire::ignite(p,cell,dugout.centre,0.,false).view.steel) return true;
        }
    }
    return false;
}

// Projection can move a clear patch of Battle's map onto a Town road,
// river or steep bank. Keep the squad near its orders, turning along the
// contour first. Buildings are handled separately by the demolition pass.
std::optional<Dugout> survey(const town::Plan& plan,const Work& w,int seed,
                             Point start,Point axis,const fire::Scene& scene) {
    const auto& land=plan.island();
    const auto roads=plan.roadsNear(start-185.,start+185.);
    const Point lateral(axis.y,-axis.x);
    Dugout d;
    d.key=(Key(seed)<<16)|Key(w.id);
    d.seats=(w.group+w.side)%2 ? 5 : 7;
    for (int i=0;i<164;++i) {
        const double angle=i*2.399963;
        const Point c=start+Point(std::sin(angle),std::cos(angle))*(i*0.83);
        if (!plan.bounds().contains(grid::cellAt(c.x,c.y)) || plan.onAirfield(c,15.) ||
            plan.onHarbour(c,15.) || plan.nearRail(c,13.) || land.reservesWater(c,12.)) continue;
        const double h=land.ground(c);
        if (h<5.4) continue;
        d.centre={c.x,h,c.y};
        bool overlaps=false;
        for (auto z:{c.y-27.,c.y+27.}) for (auto x:{c.x-27.,c.x+27.}) {
            if (const auto* cell=scene.changes(grid::cellAt(x,z)))
                for (auto& old:cell->excavations)
                    if (old.key!=d.key && glm::distance(old.centre,d.centre)<26.) overlaps=true;
        }
        if (overlaps) continue;
        for (double turn:{0.,.42,-.42,.88,-.88,1.42,-1.42}) {
            d.front=(axis*std::cos(turn)+lateral*std::sin(turn))*(w.side==1 ? 1. : -1.);
            const auto across=d.right();
            const auto high=[&](Point p,double max) { return std::abs(land.ground(p)-h)>max; };
            if (high(c+across*10.,.85) || high(c-across*10.,.85) ||
                high(c+across*5.,.65) || high(c-across*5.,.65) ||
                high(c+d.front*2.,.55) || high(c-d.front*2.,.55)) continue;
            if (w.shelter && (high(c-d.front*6.+across*3.5,1.32) ||
                              high(c-d.front*6.-across*3.5,1.32))) continue;
            if (std::any_of(roads.roads.begin(),roads.roads.end(),[&](const auto& road){
                return !town::footprintClearOfRoad(c-d.front*1.5,d.front,{12.5,5.5},*road.road);
            })) continue;
            if (!hitsFrame(plan,d,c)) return d;
        }
    }
    return {};
}

}

const Dugout* Field::dugout(int id) const {
    if (!id) return nullptr;
    auto it=dugouts_.find(id);
    return it==dugouts_.end() ? nullptr : &it->second;
}

void Field::works(Play& play,Point here) {
    const auto& s=*site_;
    for (auto& w:view_.works()) {
        if (!w.complete) continue;
        const auto* old=dugout(w.id);
        Dugout d;
        if (old) {
            if (w.ditch && old->shelter==w.shelter && old->wall==w.wall &&
                old->plate==w.plate && old->bags==w.bags) continue;
            // Do not fill the occupied chamber around a visiting player.
            if ((!w.ditch || (!w.shelter && old->shelter)) && play.inTrench(*old)) continue;
            d=*old;
        } else {
            if (!w.ditch || surveyed_.contains(w.id)) continue;
            const auto start=s.project(w.at,view_.bases());
            if (glm::distance(here,start)>1650.) continue;
            surveyed_.insert(w.id);
            auto chosen=survey(plan_,w,s.opening.seed,start,glm::normalize(s.aprons[1]-s.aprons[0]),play.fires());
            if (!chosen) continue;
            d=*chosen;
        }
        d.wall=w.wall;
        d.shelter=w.shelter;
        d.bags=w.bags;
        d.plate=w.plate;
        play.excavate(d,w.ditch,!old || (w.shelter && !old->shelter));
        if (w.ditch) dugouts_[w.id]=d;
        else { crew_.forget(w.side,w.group); dugouts_.erase(w.id); }
    }
}
}

namespace fire {

void Scene::excavate(grid::CellCoord cell,const battle::Dugout& d,bool open) {
    const auto* prior=changes(cell);
    if (prior) {
        for (const auto& old:prior->excavations) if (old.key==d.key && open && old==d) return;
    }
    auto& list=edit(cell).excavations;
    std::erase_if(list,[&](auto& old){return old.key==d.key;});
    if (open) list.push_back(d);
    ++revision_;
}

void Scene::demolish(grid::CellCoord c,const gen::Placement& p) {
    if (const auto* old=state(c,p.seed); old && old->stage==Stage::Rubble) return;
    const auto q=grid::cellOrigin(c)+glm::dvec2(p.centre);
    auto b=ignite(p,c,{q.x,p.base+1.,q.y},now_,false);
    if (b.view.steel) return;
    b.view.stage=Stage::Rubble;
    std::erase_if(buildings_,[&](const auto& a){return a.cell==c && a.view.seed==p.seed;});
    publish(b);
}

}
