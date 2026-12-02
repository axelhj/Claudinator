// The seed's world catalogue. Terrain, settlements and roads are planned in the active
// region. Their coordinates are local; catalogue origins live in a separate frame.
#pragma once

#include "grid.hpp"

#include <array>
#include <cstdint>

namespace town {

inline constexpr unsigned kRegionCount = 7, kMetroRegion = 1;

struct RegionFrame {
    unsigned id = 0;
    std::uint64_t worldSeed = 0;
    std::uint64_t terrainSeed = 0;
    glm::dvec2 origin{0.0};  // catalogue metres
    grid::Bounds bounds{glm::ivec2(grid::kWorldCells / 2 * grid::kTravelScale)};
    int population = 0;      // primary city's metro population, before its layout is built

    bool home() const { return id == 0; }
    grid::Bounds coreBounds() const {
        return {glm::max(bounds.halfCells / grid::kTravelScale, glm::ivec2(grid::kWorldCells / 2))};
    }
    glm::dvec2 toWorld(glm::dvec2 local) const { return origin + local; }
    glm::dvec2 toLocal(glm::dvec2 global) const { return global - origin; }
};

using RegionCatalogue = std::array<RegionFrame, kRegionCount>;
RegionCatalogue catalogue(std::uint64_t seed);

}  // namespace town
