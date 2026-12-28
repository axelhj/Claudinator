#include "fire.hpp"
#include "detonation.hpp"
#include "gen/colliders.hpp"

#include <algorithm>
#include <cmath>

namespace fire {

// Battle reports direct hits on groups. The fighter bomb additionally
// demolishes every building whose nearest wall falls inside its core.
void Scene::impact(const gen::Placement& p,grid::CellCoord cell,glm::dvec2 at,float radius,bool destructive,float core) {
    const auto* old=state(cell,p.seed);
    if (old && (!destructive || old->stage==Stage::Rubble)) return;
    const auto origin=grid::cellOrigin(cell);
    const auto local=glm::vec2(at-origin);
    const auto d=local-p.centre;
    const glm::vec2 q(glm::dot(d,glm::vec2(p.forward.y,-p.forward.x)),glm::dot(d,p.forward));
    if (glm::distance(q,glm::clamp(q,p.footprint.min,p.footprint.max))>radius+1.f) return;
    float best=radius;
    glm::vec2 contact{};
    bool touched=false,inside=false;
    for (const auto& box:gen::buildingBoxes(p)) {
        const auto centre=glm::vec2(box.centre.x,box.centre.z);
        const auto half=glm::vec2(box.half.x,box.half.z);
        const glm::vec2 right(box.forward.y,-box.forward.x);
        const glm::vec2 uv(glm::dot(local-centre,right),glm::dot(local-centre,box.forward));
        auto edge=glm::clamp(uv,-half,half);
        const auto dist=glm::distance(uv,edge);
        if (dist>best) continue;
        touched=true;
        inside=dist==0.f;
        if (inside) {
            // For a small round on a broad roof, light the nearest wall.
            const auto inset=half-glm::abs(uv);
            const int axis=inset.x<inset.y ? 0 : 1;
            edge[axis]=std::copysign(half[axis],uv[axis]);
        }
        best=dist;
        contact=centre+right*edge.x+box.forward*edge.y;
        if (inside) break;
    }
    const bool ruin=destructive && best<=core;
    if (!touched || (!ruin && old)) return;
    auto b=ignite(p,cell,{origin.x+contact.x,p.base+1.5,origin.y+contact.y},now_,!ruin);
    if (ruin) {
        b.view.stage=Stage::Rubble;
        std::erase_if(buildings_,[&](const auto& a){return a.cell==cell && a.view.seed==p.seed;});
    }
    publish(b);
    if (!ruin) buildings_.push_back(std::move(b));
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
