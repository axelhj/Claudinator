#include "fire.hpp"
#include "forest_fire.hpp"
#include "fire_panels.hpp"
#include "demolition_mass.hpp"
#include "detonation.hpp"
#include "gen/colliders.hpp"
#include "gen/showroom.hpp"

#include <algorithm>
#include <cmath>

namespace fire {

void Building::sources(std::vector<fx::Source>& out,double now) const {
    if (!view.burning()) return;
    const auto first=out.size();
    if (now<start) {
        if (now<start-kExteriorBurn) return;
        for (const auto& pane:vents) {
            if (pane.distance>3.5f || out.size()-first>=6) break;
            out.push_back({world(pane.centre+pane.normal*.58f),{},.85f,.86f});
        }
        out.push_back({world(view.hit),{},1.f,1.f,0.,true});
        return;
    }
    const bool open=view.stage==Stage::Vented;
    if (view.house) out.push_back({world(view.hit),{},.64f,.95f});
    unsigned n=0;
    for (const auto& pane:vents) {
        if (n>=(slot ? 2u : 6u) || out.size()-first>=6) break;
        if (!view.affected(pane.centre)) continue;
        const auto dir=glm::vec3(world(pane.normal)-origin);
        const float intensity=.9f+.1f*std::sin(float(now)*3.f+pane.distance);
        out.push_back({world(pane.centre+pane.normal*(open ? .32f : -.58f)),
                       dir*(open ? 2.8f : 0.f),open ? 1.f : 0.f,open ? intensity : .29f});
        ++n;
    }
    if (!n && !view.house && open) out.push_back({world(view.hit),{},.85f,.9f});
    if (out.size()>first) out[first].seatOfFire=true;
}

void Scene::light(const gen::Placement& p,grid::CellCoord c,glm::dvec3 hit,bool explosive,float reach,Payload payload) {
    strike(p,c,hit,explosive,reach,payload,explosive || payload!=Payload::Standard);
}

void Scene::strike(const gen::Placement& p,grid::CellCoord c,glm::dvec3 hit,bool explosive,
                   float reach,Payload payload,bool exterior,bool roof) {
    if (p.fuel) return;
    const auto* s=state(c,p.seed);
    if (s && (s->stage==Stage::Rubble || s->damage.levelled() ||
              (s->ruined() && (!explosive || payload==Payload::Napalm)))) return;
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
    // A warehouse hall and its office annex share one placement. The
    // hall is a single open volume, independent of the office storeys.
    if (roof && v.industrial && !b.levels.empty()) {
        const auto& hall=b.levels.back();
        if (gen::parcel::distance(hall.bounds,{},{v.hit.x,v.hit.z})<.05f) {
            v.bottom=hall.base;
            v.top=b.nextFloor=hall.top;
        }
    }
    if (payload==Payload::Napalm && !v.steel) explosive=false;
    if (explosive && !v.steel) {
        if (s) {
            v.damage.retain(s->damage);
            for (const auto& a:buildings_) if (a.cell==c && a.view.seed==p.seed)
                v.damage.retain(a.view.damage);
        }
        v.damage.hit(payload==Payload::Missile ? kMissileJ : kAircraftBombJ);
        if (!v.damage.roofGone() && (!s || !s->ruined())) explosive=false;
    }
    if (explosive && !v.steel) {
        b.collapse=now_;
        b.bottleDelay=0.;
        v.stage=s && s->stage==Stage::Shell ? Stage::Shell : Stage::Collapsed;
        b.burst=!s || !s->ruined() || std::any_of(buildings_.begin(),buildings_.end(),[&](const auto& a) {
            return a.cell==c && a.view.seed==p.seed && a.burst && a.view.ruined();
        });
        std::erase_if(buildings_,[&](const auto& a){return a.cell==c && a.view.seed==p.seed;});
    } else {
        if (exterior) {
            b.start=now_+kExteriorBurn;
            v.radius=0.f;
        }
        if (s) {
            b.slot=s->extra.size()+1;
            b.bottleDelay=0.;
        }
        if (explosive) {
            v.hit.y=glm::clamp(v.hit.y,v.bottom+.2f,v.top-.2f);
            bool repeated=false,open=false;
            if (s) for (const auto& hole:s->breaches) {
                if (hole.glassOnly || hole.bottom!=v.bottom || hole.top!=v.top) continue;
                repeated=true;
                open|=hole.covers(v.hit) && (!roof || hole.roof);
            }
            const int hits=s ? deckHits(s->breaches,v.bottom) : 0;
            const bool heavy=payload!=Payload::Standard && !v.industrial && v.floors>1 &&
                             v.bottom>0.f && hits<kSlabFailureHits &&
                             (p.type!=gen::BuildingType::Civic || v.bottom>p.model().civic.plinth);
            Breach panel{v.hit,v.bottom,v.top,roof ? blast::FighterBomb::core*.7f : reach};
            panel.roof=roof;
            if (open) {
                if (payload==Payload::Standard || v.industrial || v.floors<2) return;
                const auto next=panels(b,*s,false);
                if (!next.empty()) {
                    panel=next.front();
                    v.hit=panel.hit;
                } else if (heavy) panel.radius=0.f;
                else return;
            }
            panel.heavy=heavy;
            b.floorBurst=heavy && hits+1==kSlabFailureHits;
            v.breaches.push_back(panel);
            b.burst=true;
            b.extent=std::max(b.extent,panel.radius);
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
                    // Pending heat has radius zero, so a spatial test alone
                    // would stack one new fire per rocket on this storey.
                    const auto lit=[&](const BurnArea& a){return a.bottom==floor.base;};
                    if (lit(*s) || std::any_of(s->extra.begin(),s->extra.end(),lit)) continue;
                    auto neighbour=ignite(p,c,b.world(local),b.start+8.);
                    neighbour.slot=s->extra.size()+1;
                    neighbour.view.radius=0.f;
                    neighbour.extent=4.2f;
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

void Scene::impact(const gen::Placement& p,grid::CellCoord cell,glm::dvec2 at,float radius,bool destructive,
                   float core,std::optional<double> altitude,Payload payload) {
    const auto* old=state(cell,p.seed);
    if (old && ((!destructive && !altitude) || old->stage==Stage::Rubble)) return;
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
        const gen::Footprint bounds{-half,half};
        if (p.outline.angular() && !gen::parcel::inside(bounds,p.outline,uv))
            edge=gen::parcel::nearestEdge(bounds,p.outline,uv);
        const auto h=altitude ? glm::clamp(*altitude,double(box.centre.y-box.half.y),double(box.centre.y+box.half.y)) : height;
        const float dist=std::hypot(glm::distance(uv,edge),float(altitude.value_or(h)-h));
        if (dist>best) continue;
        touched=true;
        inside=dist==0.f;
        if (inside && p.outline.angular()) edge=gen::parcel::nearestEdge(bounds,p.outline,uv);
        else if (inside) {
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
    const auto kind=payload==Payload::Standard && altitude && core>=blast::FighterBomb::core ?
                    Payload::Bomb : payload;
    // The projected wall is useful for a blast beside a building. A
    // descending bomb inside its outline instead punches through the
    // highest exposed deck at that horizontal position. A setback can
    // expose a lower terrace, and a hall may be taller than its office.
    bool roof=false;
    if (ruin && kind==Payload::Bomb && altitude && !p.fuel) {
        float top=0.f;
        if (p.dealership() && gen::parcel::distance(p.footprint,p.outline,q)<.05f) top=gen::kShowHeight;
        else if (const auto plan=gen::interiorPlan(p,origin)) {
            for (const auto& floor:plan->floors)
                if (gen::parcel::distance(floor.bounds,p.outline,q)<.05f) top=std::max(top,floor.top);
            if (plan->hall && gen::parcel::distance(plan->hall->bounds,{},q)<.05f)
                top=std::max(top,plan->hall->height);
        }
        if (top>0.f && *altitude>=p.base+top-.28f) {
            contact=local;
            height=p.base+top-.1f;
            roof=true;
        }
    }
    const float reach=payload!=Payload::Standard ? 2.45f : core>0.f ? 14.f : 10.f;
    strike(p,cell,{origin.x+contact.x,height,origin.y+contact.y},ruin,reach,kind,true,roof);
}

void Scene::drop(const Building& b,Structure& s,std::size_t index,double when) {
    if (s.industrial || s.floors<2 || s.breaches[index].glassOnly) return;
    auto& cut=s.breaches[index];
    const double lands=when+std::sqrt(std::max(0.f,cut.hit.y)*2./9.81);
    cut.airborne=lands>now_;
    Falling event{b.cell,s.seed,index,lands,when};
    for (const auto& f:b.levels) if (f.base==cut.bottom && f.top==cut.top) {
        const auto centre=f.bounds.centre(),size=f.bounds.size();
        event.impact=b.world({cut.hit.x,0.f,cut.hit.z});
        event.centre=b.world({centre.x,0.f,centre.y});
        event.wall=debris::newWall(f,s.breaches,index,b.outline);
        event.deck=debris::deck(f,s.breaches,index,b.outline);
        event.radius=std::clamp(.39f*std::min(size.x,size.y),2.6f,16.f);
        break;
    }
    // Count failures at the same simulation instant. Decks land at different times.
    if (event.deck>0.f) for (auto& earlier:falling_) {
        if (earlier.failedAt!=when || earlier.seed!=s.seed || earlier.cell!=b.cell || earlier.deck<=0.f) continue;
        ++earlier.floors;
        ++event.floors;
    }
    falling_.push_back(event);
}

void Scene::land(glm::dvec3 focus,fx::Particles* particles) {
    std::erase_if(falling_,[&](const auto& event) {
        if (event.lands>now_) return false;
        auto& cell=edit(event.cell);
        for (auto& s:cell.buildings) if (s.seed==event.seed && event.index<s.breaches.size()) {
            s.breaches[event.index].airborne=false;
            if (particles && glm::distance(event.impact,focus)<900.) {
                if (event.wall>.01f)
                    particles->dust(event.impact,{},.52f+.28f*std::sqrt(event.wall),event.wall);
                if (event.deck>.01f) particles->deckDust(event.centre,event.deck,event.radius,event.floors);
            }
            ++revision_;
            break;
        }
        return true;
    });
}

// Vent a group of windows once per storey. The glass never joins the
// street rubble and cannot count towards a later structural hit.
void Scene::erode(const Building& b,double dt,fx::Particles* particles) {
    const double when=b.start+kVentAge;
    if (now_<when || b.view.stage>=Stage::Vented) return;
    const auto* s=state(b.cell,b.view.seed);
    const auto spent=[&](const BurnArea& a) {
        return a.bottom==b.view.bottom && a.stage>=Stage::Vented;
    };
    if (!s || s->ruined() || spent(*s) || std::any_of(s->extra.begin(),s->extra.end(),spent)) return;
    const auto cuts=panels(b,*s,true);
    if (cuts.empty()) return;
    auto& cell=edit(b.cell);
    auto& damage=*std::find_if(cell.buildings.begin(),cell.buildings.end(),
        [&](const auto& a){return a.seed==b.view.seed;});
    damage.breaches.insert(damage.breaches.end(),cuts.begin(),cuts.end());
    if (particles && dt<1.) panelDebris(b,*particles,cuts);
}

bool Scene::scorch(grid::CellCoord cell,const Scorch& mark,bool destructive,std::vector<Tree>* affected) {
    bool newMark=false;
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
        if (!covered) { edit(cell).marks.push_back(mark); ++revision_; newMark=true; }
    }
    const auto grove=groves_.find(grid::key(cell));
    if (grove==groves_.end()) return newMark;
    for (const auto& t:grove->second.roots) {
        const auto delta=t.base-mark.centre;
        const glm::vec2 xz(delta.x,delta.z);
        const float h=delta.y-glm::dot(mark.slope,xz);
        const float dist=std::sqrt(glm::dot(xz,xz)+h*h);
        if (dist>(dropped ? blast::FighterBomb::ignite : mark.radius+t.crown*.5f)) continue;
        if (!destructive || dist>(dropped ? blast::FighterBomb::strip : mark.radius*.47f+t.radius)) {
            const auto prior=embers_.size();
            light({cell,t});
            if (affected && embers_.size()!=prior) affected->push_back({cell,t});
            continue;
        }
        if (const auto* prior=changes(cell); prior && prior->missing(t.base)) continue;
        if (affected && !litTrees_.contains(rootKey({cell,t}))) {
            const auto* old=changes(cell);
            if (!old || std::none_of(old->trees.begin(),old->trees.end(),[&](const auto& snag) { return snag.base==t.base; }))
                affected->push_back({cell,t});
        }
        if (dropped && !t.shrub() && dist>blast::FighterBomb::core) {
            if (const auto* old=changes(cell); old && std::any_of(old->trees.begin(),old->trees.end(),
                [&](const Trunk& snag){return snag.base==t.base;})) continue;
            edit(cell).charTree(t,now_);
            std::erase_if(embers_,[&](auto& e){return e.tree.cell==cell && e.tree.trunk.base==t.base;});
            ++revision_;
            continue;
        }
        auto& damage=edit(cell);
        damage.uprooted.push_back(t.base);
        damage.removeSnag(t.base);
        std::erase_if(embers_,[&](auto& e){return e.tree.cell==cell && e.tree.trunk.base==t.base;});
        ++revision_;
    }
    return newMark;
}

}
