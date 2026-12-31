#pragma once

#include <algorithm>
#include <cmath>

namespace town {

inline constexpr double kStreetPitch=14.;
inline double clearKerbOffset(double metres) {
    constexpr double limit=.5*kStreetPitch-2.7;
    const auto offset=std::remainder(metres,kStreetPitch);
    return std::clamp(offset,-limit,limit)-offset;
}

}
