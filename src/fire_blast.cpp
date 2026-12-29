#include "fire.hpp"
#include "detonation.hpp"
#include "gen/colliders.hpp"

#include <algorithm>
#include <cmath>

namespace fire {

void Scene::light(const gen::Placement& p,grid::CellCoord c,glm::dvec3 hit,bool explosive,float reach) {
    if (p.fuel) return;
    const auto* s=state(c,p.seed);
    if (s && s->ruined()) return;
    if (s && !explosive) {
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
    if (explosive && !v.steel) {
        b.collapse=now_;
        b.bottleDelay=0.;
        v.stage=Stage::Collapsed;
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
            if (s) for (const auto& hole:s->breaches) {
                if (hole.bottom!=v.bottom || hole.top!=v.top) continue;
                const auto d=hole.hit-v.hit;
                if (glm::length(glm::vec2(d.x,d.z))+reach<=hole.radius+.35f) return;
            }
            v.breaches.push_back({v.hit,v.bottom,v.top,reach});
            b.burst=true;
            b.extent=v.radius=reach;
            b.start=now_-60.;
            v.stage=Stage::Vented;
        }
    }
    publish(b);
    buildings_.push_back(std::move(b));
}

// Air-dropped weapons know their contact height. Abstract battle reports
// have only a footprint, so use the nearest ground-floor wall for those.
void Scene::impact(const gen::Placement& p,grid::CellCoord cell,glm::dvec2 at,float radius,bool destructive,
                   float core,std::optional<double> altitude) {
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
    light(p,cell,{origin.x+contact.x,height,origin.y+contact.y},ruin,core>0.f ? 14.f : 10.f);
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
