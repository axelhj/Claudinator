#pragma once

#include <glm/vec3.hpp>

namespace military {
constexpr glm::vec3 stripe(int side) {
    return side == 1 ? glm::vec3(.72f,.24f,.105f) : glm::vec3(.18f,.49f,.69f);
}
}
