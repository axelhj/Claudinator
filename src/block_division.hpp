#pragma once

#include "plots.hpp"

namespace town::blocks {

// Keep at least 28 degrees between a diagonal and each incident street.
inline bool diagonalFits(glm::dvec2 a,glm::dvec2 b,glm::dvec2 left,glm::dvec2 right) {
    const auto axis=glm::normalize(b-a);
    for (const auto p:{left,right})
        if (glm::dot(axis,glm::normalize(p-a))>.88 || glm::dot(-axis,glm::normalize(p-b))>.88)
            return false;
    return true;
}

// The former junction is the new frontage midpoint. Compute its normal
// from both approaches so skewed streets still face the lot.
inline void faceStreet(Plot& lot,glm::dvec2 anchor,glm::dvec2 interior,glm::dvec2 across,double corridor) {
    lot.front=glm::normalize(glm::dvec2(across.y,-across.x));
    if (glm::dot(lot.front,interior-anchor)>0.) lot.front=-lot.front;
    lot.centre=anchor-lot.front*(corridor+lot.verge+.5*lot.size.y);
}

}
