#pragma once

#include "rng.hpp"

#include <glm/glm.hpp>

namespace gen {

// One planting proposal per 8 m square. Keep the chance and both offsets
// together so distant trees have the same roots as their near counterparts.
struct ForestSample {
    static constexpr int pitch=8;
    Rng random;
    float chance;
    glm::dvec2 offset;

    ForestSample(std::uint64_t seed,glm::ivec2 square)
        : random(rng::hash(seed,0xF0,square.x,square.y)),chance(random.uniform()),
          offset(random.uniform(.1f,.9f),random.uniform(.1f,.9f)) {}
};

} // namespace gen
