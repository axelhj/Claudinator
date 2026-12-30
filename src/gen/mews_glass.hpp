#pragma once

#include "gen/mews_path.hpp"
#include "scene.hpp"

#include <span>

namespace gen::mews {

// The rear of a tower sees the building across its lane. Give the
// reflection a finite width and a depth for parallax, in wall-local metres.
// Keep window identity, UVs and the breakable surface exactly as drawn.
inline void lobbyReflection(std::span<Vertex> vertices,const Placement& p,const Placement& opposite) {
    const auto lo=opposite.footprint.min,hi=opposite.footprint.max;
    const auto centre=opposite.centre+lo.y*opposite.forward+.5f*(lo.x+hi.x)*right(opposite);
    const auto side=right(p);
    const float half=.5f*(hi.x-lo.x)*glm::dot(-side,right(opposite));
    if (half<=1.f || half>=128.f) return;
    const auto at=local(p,centre);
    for (auto& vertex:vertices) {
        if (vertex.normal.z>-.99f || (vertex.windowId>>24)!=0x57u ||
            (vertex.material!=unsigned(Material::Glass) && vertex.material!=unsigned(Material::CarGlass))) continue;
        const float x=vertex.pos.x-at.x;
        const float gap=wall(opposite,p.centre+vertex.pos.x*side,-p.forward)+vertex.pos.z;
        // The tint for these lobby panes is white. The packed RGB format
        // is unsigned, so a sub-unit half-width carries the sign of x.
        vertex.color={std::abs(x),x<0 ? half/128.f : half,std::max(1.5f,gap)};
    }
}

} // namespace gen::mews
