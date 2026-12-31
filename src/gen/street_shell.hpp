#pragma once

#include "gen/placement.hpp"
#include "gen/parcel_geometry.hpp"
#include "street_block.hpp"

namespace gen {

// Only the solid, rectangular portions of sealed buildings can block a
// view. Keep the volume inside the deepest recessed window and well below
// the cornice. Doors and breaches are handled by omitting the active shell.
inline cull::Shell streetShell(const Placement& p,const BuildingParams& model) {
    Footprint box;
    float height;
    if (model.type==BuildingType::Loft || model.type==BuildingType::Office || model.type==BuildingType::RowHouse) {
        if (p.facility!=Facility::None) return {};
        box=parcel::core(model.office.box,p.outline);
        height=facadeHeight(model.office.facade);
    } else if (model.type==BuildingType::HighRise) {
        const auto sections=highRiseSections(model.highRise);
        if (sections.empty()) return {};
        const auto& top=sections.back();
        box=top.box;
        height=top.base+facadeHeight(top.facade);
    } else return {};
    const auto offset=box.centre();
    const auto right=glm::vec2(p.forward.y,-p.forward.x);
    return {p.centre+right*offset.x+p.forward*offset.y,p.forward,
            .5f*box.size()-1.f,p.base+.22f,p.base+height-.65f};
}

inline void recordBuilding(std::vector<cull::Building>& draws,const std::vector<Vertex>& vertices,
                           std::size_t first,const Placement& p,cull::Shell shell) {
    if (vertices.size()<=first) return;
    cull::Aabb bounds;
    for (auto k=first;k<vertices.size();++k) {
        bounds.min=glm::min(bounds.min,vertices[k].pos);
        bounds.max=glm::max(bounds.max,vertices[k].pos);
    }
    draws.push_back({std::uint32_t(first),std::uint32_t(vertices.size()),p.seed,bounds,shell});
}

}
