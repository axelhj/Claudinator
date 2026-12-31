#pragma once

#include "plots.hpp"
#include "free_corners.hpp"
#include <optional>

namespace town::blocks {

// Keep at least 28 degrees between a diagonal and each incident street.
inline bool diagonalFits(glm::dvec2 a,glm::dvec2 b,glm::dvec2 left,glm::dvec2 right) {
    const auto axis=glm::normalize(b-a);
    for (const auto p:{left,right})
        if (glm::dot(axis,glm::normalize(p-a))>.88 || glm::dot(-axis,glm::normalize(p-b))>.88)
            return false;
    return true;
}

// A divider may already have the two end junctions of neighbouring
// streets. Draw its intermediate corner freely inside the block,
// preserving room for both sidewalks at each junction.
template<class Valid>
std::optional<glm::dvec2> freeDivider(std::uint64_t seed,glm::dvec2 a,glm::dvec2 b,
                                     glm::dvec2 left,glm::dvec2 right,double minimum,int& pending,Valid valid) {
    // When no point fits, carry this choice to the next randomly
    // ordered divider. Narrow blocks otherwise skew the citywide share.
    pending+=freeCorners(seed);
    if (!pending) return {};
    Rng draw(rng::hash(seed,0xF35E));
    const auto along=glm::normalize(b-a);
    const glm::dvec2 across(-along.y,along.x);
    const double span=glm::length(a-b);
    const double spread=std::min({.24*span,glm::abs(glm::dot(left-a,across))*.52,
                                  glm::abs(glm::dot(right-a,across))*.52});
    if (spread<4. || glm::length(glm::dvec2(span*.5,spread))<minimum) return {};
    for (int i=0;i<48;++i) {
        const double run=draw.uniform(.24f,.76f);
        const double side=draw.uniform(-1.f,1.f)*spread;
        if (std::abs(side)<.16*spread) continue;
        const auto p=glm::mix(a,b,run)+across*side;
        if (glm::distance(p,a)<minimum || glm::distance(p,b)<minimum) continue;
        const auto clear=[&](glm::dvec2 end,glm::dvec2 next) {
            const auto leg=p-end,edge=next-end;
            const auto cross=[](glm::dvec2 u,glm::dvec2 v){return u.x*v.y-u.y*v.x;};
            return cross(leg,edge)*cross((a+b)*.5-end,edge)>0. &&
                   glm::dot(glm::normalize(leg),glm::normalize(edge))<.88;
        };
        if (clear(a,left) && clear(a,right) && clear(b,left) && clear(b,right) && valid(p)) {
            --pending;
            return p;
        }
    }
    return {};
}

// The former junction is the new frontage midpoint. Compute its normal
// from both approaches so skewed streets still face the lot.
inline void faceStreet(Plot& lot,glm::dvec2 anchor,glm::dvec2 interior,glm::dvec2 across,double corridor) {
    lot.front=glm::normalize(glm::dvec2(across.y,-across.x));
    if (glm::dot(lot.front,interior-anchor)>0.) lot.front=-lot.front;
    lot.centre=anchor-lot.front*(corridor+lot.verge+.5*lot.size.y);
}

}
