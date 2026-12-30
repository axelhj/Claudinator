#pragma once

#include "gen/distant_forest.hpp"
#include "vertex_pack.hpp"

namespace gen::treeline {

// The world generator appends the crowns last. The stable material
// partition therefore places them at the end of the cutout range, after
// any other leaf geometry and before water and translucent windows.
inline std::uint32_t crownCount(const pack::Mesh& mesh) {
    const auto first=mesh.indices.begin()+mesh.opaqueIndices;
    const auto end=mesh.indices.begin()+mesh.translucentOffset;
    const auto at=std::partition_point(first,end,[&](std::uint32_t index){
        return mesh.vertices[index].windowId!=kCrowns;
    });
    return std::uint32_t(end-at);
}

// Keep the boundary conservative relative to crownScale. Very distant
// tiles still provide the shaded canopy and the full urban skyline.
inline bool inRange(const cull::Aabb& bounds,glm::vec3 eye) {
    const auto near=glm::clamp(eye,bounds.min,bounds.max)-eye;
    return glm::dot(near,near)<19032.f*19032.f;
}

template<class Draw>
std::uint32_t withoutCrowns(std::uint32_t first,std::uint32_t end,std::uint32_t translucent,
                            std::uint32_t count,Draw draw) {
    const auto begin=std::clamp(translucent-count,first,end);
    const auto stop=std::clamp(translucent,first,end);
    if (begin>first) draw(first,begin-first);
    if (end>stop) draw(stop,end-stop);
    return end-first-(stop-begin);
}

} // namespace gen::treeline
