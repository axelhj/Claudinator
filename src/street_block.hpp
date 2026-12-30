#pragma once

#include "cull.hpp"
#include <cstdint>

namespace cull {

// A conservative inner volume of a closed building. It deliberately omits
// projecting bays, entrance steps, eaves, setbacks, crowns and roof fixtures.
struct Shell {
    glm::vec2 centre{}, front{};
    glm::vec2 half{};
    float bottom=0, top=0;
    bool valid() const { return top > bottom && half.x>0 && half.y>0; }
};

// Indices describe opaque geometry only, in the same buffer as the whole
// cell. Other passes and aerial cameras can keep drawing one contiguous mesh.
struct Building {
    std::uint32_t first=0, end=0;
    std::uint64_t seed=0;
    Aabb bounds;
    Shell shell;
};

}