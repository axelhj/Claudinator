// Something on the road for traffic to keep clear of: a box in xz (traffic.hpp, cars.hpp).
#pragma once

#include <glm/glm.hpp>

namespace traffic {

struct Obstacle {
    glm::vec2 pos{0.0f}, forward{0.0f, 1.0f}, vel{0.0f};
    float halfLength = 0.4f, halfWidth = 0.4f;
};

}  // namespace traffic
