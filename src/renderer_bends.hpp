#pragma once

#include "bushes.hpp"
#include "vulkan_draw.hpp"

namespace vegetation {

// Pass only footprints within reach of this cell. A wake follows the
// direction of travel, including when a car backs up through vegetation.
inline int tracks(vk::DrawUniforms& draw,const phys::PlantBends& bends,glm::dvec3 cell,glm::dvec3 origin) {
    draw.uBendCount=0;
    for (const auto& b:bends.bushes) {
        const auto local=b.base-cell;
        if (local.x<-.05 || local.z<-.05 || local.x>grid::kCellSize+.05 || local.z>grid::kCellSize+.05) continue;
        const int i=draw.uBendCount++;
        draw.uBendAt[i].value={glm::vec3(b.base-origin),b.height};
        draw.uBendBy[i].value=b.by;
        if (std::size_t(draw.uBendCount)==draw.uBendAt.size()) break;
    }
    int count=0;
    for (const auto& p:bends.vehicles) {
        const glm::dvec3 at(p.pos.x,p.y,p.pos.y);
        const glm::dvec2 local(at.x-cell.x,at.z-cell.z);
        const float speed=glm::dot(p.vel,p.forward);
        const float trail=std::min(9.f,std::abs(speed)*.48f);
        const float reach=p.halfLength+p.halfWidth+trail+1.f;
        if (glm::distance(local,glm::clamp(local,glm::dvec2(0),glm::dvec2(grid::kCellSize)))>reach) continue;
        draw.uTrackAt[count].value={glm::vec3(at-origin),trail};
        draw.uTrackBox[count].value={speed<0.f ? -p.forward : p.forward,p.halfLength,p.halfWidth};
        if (std::size_t(++count)==draw.uTrackAt.size()) break;
    }
    draw.uTrackCount=0;
    return count;
}

}
