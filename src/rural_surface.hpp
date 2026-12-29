#pragma once

#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>

namespace town {

// Short access lanes are less likely to be maintained far from a town.
// This depends only on permanent settlements, never the order in which
// neighbouring districts or their roads stream in.
inline bool remoteAccess(const Plan& plan,glm::dvec2 at) {
    if (glm::length(at)<75000.) return false;
    return std::none_of(plan.towns().begin(),plan.towns().end(),[&](const auto& place) {
        return glm::distance(at,place.centre)<(place.city ? 18000. : 6000.);
    });
}

inline bool dirtAccess(const Plan& plan,glm::dvec2 at,std::uint64_t seed) {
    const auto pick=seed%100;
    return pick<14 || (pick<50 && remoteAccess(plan,at));
}

inline bool dirtTrack(const Plan& plan,const Track& track) {
    return dirtAccess(plan,track.pts.front(),rng::hash(plan.seed(),0x1A4E,track.farmI,track.farmJ));
}

}
