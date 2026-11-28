// Something on the road for traffic to keep clear of: a box in xz (traffic.hpp, cars.hpp), at a
// height: things more than kLevel apart are on different levels (a viaduct over a street).
#pragma once

#include <glm/glm.hpp>

#include <cmath>

namespace traffic {

struct Obstacle {
    glm::vec2 pos{0.0f}, forward{0.0f, 1.0f}, vel{0.0f};
    float halfLength = 0.4f, halfWidth = 0.4f;
    float y = 0.0f;
};

inline constexpr float kLevel = 3.0f;
inline bool sameLevel(float a, float b) { return std::abs(a - b) < kLevel; }

}  // namespace traffic
