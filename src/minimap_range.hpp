#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace hud {

// Keep a street-scale view while hovering, including in a vertical climb.
// Beyond the drift allowance, add 20 seconds of travel across the ground.
inline float flightRange(glm::vec3 velocity, bool metro) {
    const float speed = glm::length(glm::vec2(velocity.x, velocity.z));
    return std::min(metro ? 9000.f : 5000.f, 200.f + 20.f * std::max(0.f, speed - 3.f));
}

// Ease the map scale in log space so the same zoom ratio takes the same
// time at either end of the range, even when stopping from jet speed.
inline float smoothRange(float current, float target, float dt) {
    const float weight = -std::expm1(-2.8f * std::max(0.f, dt));
    return current * std::pow(target / current, weight);
}

} // namespace hud
