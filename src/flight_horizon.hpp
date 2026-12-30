#pragma once

#include <glm/glm.hpp>

namespace world {
// The streamed terrain and the clip plane must open out together.
// At a 7 km cruise a height-only 12:1 frustum clipped at 84 km, well
// inside the 125 km terrain ring that was already resident.
inline constexpr double kLowHorizon=60000.;
inline double flightHorizon(double height) {
    return glm::mix(kLowHorizon,125000.,glm::smoothstep(2300.,7000.,height));
}
}
