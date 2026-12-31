#pragma once

#include "sea.hpp"
#include "terrain.hpp"

namespace sea {

// Swell reaches low river mouths, fading over the half-width of the river.
// Inland lakes, ponds and streams retain their own waterline.
inline std::optional<double> inlandSurface(const terrain::Island& land,glm::dvec2 p,float seconds) {
    const auto level=land.inlandWaterLevel(p);
    if (!level || *level>=1.5) return level;
    const auto river=land.watershed().sample(p);
    if (!river || river->kind!=terrain::Watercourse::River || river->signedBankDistance>=0. ||
        river->surface!=*level || river->halfWidth<=0.) return level;
    const auto inland=std::max(glm::smoothstep(0.,1.5,*level),glm::smoothstep(0.,river->halfWidth,land.shore(p)));
    return glm::mix(double(height(p,seconds)),*level,inland);
}

inline double surface(const terrain::Island& land,glm::dvec2 p,float seconds) {
    if (const auto level=inlandSurface(land,p,seconds)) return *level;
    return height(p,seconds);
}

}
