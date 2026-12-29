#include "fire.hpp"
#include "fire_panels.hpp"
#include "detonation.hpp"
#include "gen/colliders.hpp"

#include <algorithm>
#include <cmath>

namespace fire {

void Building::sources(std::vector<fx::Source>& out,double now) const {
    if (!view.burning()) return;
    if (now<start) {
        // Fuel burns against the exposed face before igniting the room.
        for (const auto& pane:vents) {
            if (pane.distance>3.5f || out.size()>=26) break;
            out.push_back({world(pane.centre+pane.normal*.58f),{},.85f,.86f});
        }
        if (out.size()<26) out.push_back({world(view.hit),{},1.f,1.f});
        return;
    }
    const bool open=view.stage==Stage::Vented;
    if (view.house && out.size()<26) out.push_back({world(view.hit),{},.64f,.95f});
    unsigned n=0;
    for (const auto& pane:vents) {
        if (n>=(slot ? 2u : 6u) || out.size()>=26) break;
        if (!view.affected(pane.centre)) continue;
        const auto dir=glm::vec3(world(pane.normal)-origin);
        const float intensity=.9f+.1f*std::sin(float(now)*3.f+pane.distance);
        out.push_back({world(pane.centre+pane.normal*(open ? .32f : -.58f)),
                       dir*(open ? 2.8f : 0.f),open ? 1.f : 0.f,open ? intensity : .29f});
        ++n;
    }
    if (!n && !view.house && open && out.size()<26) out.push_back({world(view.hit),{},.85f,.9f});
}

void Scene::light(const gen::Placement& p,grid::CellCoord c,glm::dvec3 hit,bool explosive,float reach,Payload payload) {
    if (p.fuel) return;
    const auto* s=state(c,p.seed);
    if (s && s->ruined()) return;
    if (s && (!explosive || (payload==Payload::Napalm && !s->steel))) {
        const auto origin=grid::cellOrigin(c);
        const auto d=glm::vec3(hit-glm::dvec3(origin.x+p.centre.x,p.base,origin.y+p.centre.y));
        const auto f=p.forward;
        const glm::vec3 local(f.y*d.x-f.x*d.z,d.y,f.x*d.x+f.y*d.z);
        const auto same=[&](const BurnArea& a){
            return std::abs(a.hit.y-local.y)<1.9f && glm::distance(a.hit,local)<2.1f;
        };
        if (same(*s) || std::any_of(s->extra.begin(),s->extra.end(),same)) return;
        if (const auto* a=s->area(local); a && a->stage==Stage::Scorched) return;
    }
    auto b=ignite(p,c,hit,now_);
    auto& v=b.view;
    const bool napalm=payload==Payload::Napalm;
    if (napalm && !v.steel) {
        explosive=false;
        if (v.house) {
            b.start=now_+4.;
            v.radius=0.f;
        }
    }
    if (explosive && !v.steel) {
        b.collapse=now_;
        b.bottleDelay=0.;
        v.stage=Stage::Collapsed;
        b.burst=true;
        std::erase_if(buildings_,[&](const auto& a){return a.cell==c && a.view.seed==p.seed;});
    } else {
        if (s) {
            b.slot=s->extra.size()+1;
            b.bottleDelay=0.;
        }
        if (explosive) {
            // Damage follows the slab containing the point of contact, never
            // the radius of the crater projected down to ground level.
            v.hit.y=glm::clamp(v.hit.y,v.bottom+.2f,v.top-.2f);
            bool repeated=false,open=false;
            if (s) for (const auto& hole:s->breaches) {
                if (hole.bottom!=v.bottom || hole.top!=v.top) continue;
                repeated=true;
                open|=hole.covers(v.hit);
            }
            // Sustained fire and ordinary cladding damage never drop a slab.
            const int hits=s ? deckHits(s->breaches,v.bottom) : 0;
            const bool heavy=payload!=Payload::Standard && !v.industrial && v.floors>1 &&
                             v.bottom>0.f && hits<kSlabFailureHits &&
                             (p.type!=gen::BuildingType::Civic || v.bottom>p.model().civic.plinth);
            Breach panel{v.hit,v.bottom,v.top,reach};
            if (open) {
                if (payload==Payload::Standard || v.industrial || v.floors<2) return;
                const auto next=nextPanel(b,*s,false);
                if (next) {
                    panel=*next;
                    v.hit=panel.hit;
                } else if (heavy) panel.radius=0.f;
                else return;
            }
            panel.heavy=heavy;
            b.floorBurst=heavy && hits+1==kSlabFailureHits;
            v.breaches.push_back(panel);
            b.burst=true;
            b.extent=v.radius=std::max(2.8f,panel.radius);
            b.start=now_-60.;
            v.stage=Stage::Vented;
            // A second detonation can send heat through the two adjacent
            // slabs. Each gets its own fire, never another explosion.
            if (repeated && payload!=Payload::Standard && !v.industrial && v.floors>1) {
                const auto plan=gen::interiorPlan(p,grid::cellOrigin(c));
                const int level=plan->floorAt(v.hit.y);
                for (int i:{level-1,level+1}) {
                    if (i<0 || i>=v.floors) continue;
                    const auto& floor=plan->floors[i];
                    const auto& area=floor.bounds;
                    auto q=glm::clamp(glm::vec2(v.hit.x,v.hit.z),area.min,area.max);
                    const auto inset=glm::min(q-area.min,area.max-q);
                    const int axis=inset.x<inset.y ? 0 : 1;
                    q[axis]=q[axis]<area.centre()[axis] ? area.min[axis] : area.max[axis];
                    const glm::vec3 local(q.x,(floor.base+floor.top)*.5f,q.y);
                    if (s->area(local)) continue;
                    auto neighbour=ignite(p,c,b.world(local),now_-60.);
                    neighbour.slot=s->extra.size()+1;
                    neighbour.view.stage=Stage::Vented;
                    neighbour.view.radius=neighbour.extent=4.2f;
                    publish(neighbour);
                    buildings_.push_back(std::move(neighbour));
                }
                b.slot=s->extra.size()+1;
            }
        }
    }
    publish(b);
    buildings_.push_back(std::move(b));
}

// Air-dropped weapons know their contact height. Abstract battle reports
// have only a footprint, so use the nearest ground-floor wall for those.
void Scene::impact(const gen::Placement& p,grid::CellCoord cell,glm::dvec2 at,float radius,bool destructive,
                   float core,std::optional<double> altitude,Payload payload) {
    const auto* old=state(cell,p.seed);
    if (old && ((!destructive && !altitude) || old->ruined())) return;
    const auto origin=grid::cellOrigin(cell);
    const auto local=glm::vec2(at-origin);
    const auto d=local-p.centre;
    const glm::vec2 q(glm::dot(d,glm::vec2(p.forward.y,-p.forward.x)),glm::dot(d,p.forward));
    if (glm::distance(q,glm::clamp(q,p.footprint.min,p.footprint.max))>radius+1.f) return;
    float best=radius;
    double height=p.base+1.5;
    glm::vec2 contact{};
    bool touched=false,inside=false;
    for (const auto& box:gen::buildingBoxes(p)) {
        const auto centre=glm::vec2(box.centre.x,box.centre.z);
        const auto half=glm::vec2(box.half.x,box.half.z);
        const glm::vec2 right(box.forward.y,-box.forward.x);
        const glm::vec2 uv(glm::dot(local-centre,right),glm::dot(local-centre,box.forward));
        auto edge=glm::clamp(uv,-half,half);
        const auto h=altitude ? glm::clamp(*altitude,double(box.centre.y-box.half.y),double(box.centre.y+box.half.y)) : height;
        const float dist=std::hypot(glm::distance(uv,edge),float(altitude.value_or(h)-h));
        if (dist>best) continue;
        touched=true;
        inside=dist==0.f;
        if (inside) {
            // For a small round on a broad roof, light the nearest wall.
            const auto inset=half-glm::abs(uv);
            const int axis=inset.x<inset.y ? 0 : 1;
            edge[axis]=std::copysign(half[axis],uv[axis]);
        }
        height=h;
        best=dist;
        contact=centre+right*edge.x+box.forward*edge.y;
        if (inside) break;
    }
    const bool ruin=destructive && best<=core;
    if (!touched || (!ruin && old && !altitude)) return;
    const auto kind=altitude && core>=blast::FighterBomb::core ? Payload::Missile : payload;
    const float reach=payload!=Payload::Standard ? 2.45f : core>0.f ? 14.f : 10.f;
    light(p,cell,{origin.x+contact.x,height,origin.y+contact.y},ruin,reach,kind);
}

// The deck and wall open immediately. Only their share of the street pile
// waits for the fall, even if the particle pool fills or the cell streams out.
void Scene::drop(grid::CellCoord cell,Structure& s,std::size_t index,double when) {
    if (s.industrial || s.floors<2) return;
    auto& cut=s.breaches[index];
    const double lands=when+std::sqrt(std::max(0.f,cut.hit.y)*2./9.81);
    if (lands<=now_) return;
    cut.airborne=true;
    falling_.push_back({cell,s.seed,index,lands});
}

void Scene::land() {
    std::erase_if(falling_,[&](const auto& event) {
        if (event.lands>now_) return false;
        auto& cell=edit(event.cell);
        for (auto& s:cell.buildings) if (s.seed==event.seed && event.index<s.breaches.size()) {
            s.breaches[event.index].airborne=false;
            ++revision_;
            break;
        }
        return true;
    });
}

// Crossing these times works for ordinary ticks, time skips and reloads.
// Only the cell owns the accumulated cuts, so a later stage transition
// cannot restore cladding or replay fragments.
void Scene::erode(const Building& b,double dt,fx::Particles* particles) {
    const double age=now_-b.start;
    if (age<80. || age-dt>=180.) return;
    const auto step=[](double t){return std::clamp(int(std::floor((t-76.)/4.)),0,25);};
    for (int i=step(age-dt);i<step(age);++i) {
        const auto* s=state(b.cell,b.view.seed);
        if (!s || s->ruined()) break;
        const auto panel=nextPanel(b,*s,true);
        if (!panel) break;
        auto& cell=edit(b.cell);
        auto it=std::find_if(cell.buildings.begin(),cell.buildings.end(),
            [&](const auto& a){return a.seed==b.view.seed;});
        it->breaches.push_back(*panel);
        drop(b.cell,*it,it->breaches.size()-1,b.start+80.+i*4.);
        ++revision_;
        if (particles && dt<1.) b.fragments(*particles,*panel);
    }
}

void Scene::scorch(grid::CellCoord cell,const Scorch& mark,bool destructive) {
    const bool dropped=mark.dropped;
    const auto centre=glm::vec2(mark.centre.x,mark.centre.z);
    const auto toCell=glm::distance(centre,glm::clamp(centre,glm::vec2(0),glm::vec2(grid::kCellSize)));
    if (toCell<=mark.radius) {
        const auto* old=changes(cell);
        const bool covered=old && std::any_of(old->marks.begin(),old->marks.end(),[&](const auto& m) {
            return m.ownsDecal==mark.ownsDecal && m.radius>=mark.radius &&
                (dropped ? m.dropped && m.centre==mark.centre :
                           glm::distance(m.centre,mark.centre)<.18f*m.radius);
        });
        if (!covered) { edit(cell).marks.push_back(mark); ++revision_; }
    }
    const auto grove=groves_.find(grid::key(cell));
    if (grove==groves_.end()) return;
    for (const auto& t:grove->second.roots) {
        const auto delta=t.base-mark.centre;
        const glm::vec2 xz(delta.x,delta.z);
        const float h=delta.y-glm::dot(mark.slope,xz);
        const float dist=std::sqrt(glm::dot(xz,xz)+h*h);
        if (dist>(dropped ? blast::FighterBomb::ignite : mark.radius+t.crown*.5f)) continue;
        if (!destructive || dist>(dropped ? blast::FighterBomb::strip : mark.radius*.47f+t.radius)) {
            light({cell,t});
            continue;
        }
        if (const auto* prior=changes(cell); prior && prior->missing(t.base)) continue;
        // A dropped bomb strips the outer trees immediately. Leave the
        // shortened, blackened trunks in the existing burnt-tree mesh.
        if (dropped && dist>blast::FighterBomb::core) {
            if (const auto* old=changes(cell); old && std::any_of(old->trees.begin(),old->trees.end(),
                [&](const Trunk& snag){return snag.base==t.base;})) continue;
            edit(cell).trees.push_back(t);
            std::erase_if(embers_,[&](auto& e){return e.tree.cell==cell && e.tree.trunk.base==t.base;});
            ++revision_;
            continue;
        }
        auto& damage=edit(cell);
        damage.uprooted.push_back(t.base);
        std::erase_if(damage.trees,[&](auto& snag){return snag.base==t.base;});
        std::erase_if(embers_,[&](auto& e){return e.tree.cell==cell && e.tree.trunk.base==t.base;});
        ++revision_;
    }
}

}
