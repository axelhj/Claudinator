#pragma once

#include <algorithm>
#include <cmath>

namespace town {

// Street furniture begins half a pitch from the first point of the
// road and alternates sides at regular intervals along the full curve.
inline constexpr double kStreetPitch=14.;
inline double clearKerbOffset(double metres) {
    // Stay on the same pavement. Move the centre of the glowing ring
    // and its waiting pedestrian together, away from either line of props.
    constexpr double limit=.5*kStreetPitch-2.7;
    const auto offset=std::remainder(metres,kStreetPitch);
    return std::clamp(offset,-limit,limit)-offset;
}

} // namespace town
