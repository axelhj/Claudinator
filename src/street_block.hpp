#pragma once

#include "cull.hpp"
#include <cstdint>

namespace cull {

struct Shell {
    glm::vec2 centre{}, front{};
    glm::vec2 half{};
    float bottom=0, top=0;
    bool valid() const { return top > bottom && half.x>0 && half.y>0; }
};

struct Building {
    std::uint32_t first=0, end=0;
    std::uint64_t seed=0;
    Aabb bounds;
    Shell shell;
};

}