                                                                                       
                                                                                   
#pragma once

#include "grid.hpp"

#include <array>
#include <cstdint>

namespace town {

inline constexpr int kChartSide=3;
inline constexpr unsigned kRegionCount=kChartSide*kChartSide;
inline constexpr unsigned kMetroRegion=1, kDesertRegion=7, kJungleRegion=8;
inline glm::ivec2 chartIndex(unsigned id) {
    return {int(id)%kChartSide,int(id)/kChartSide};
}

struct RegionFrame {
    unsigned id = 0;
    std::uint64_t worldSeed = 0;
    std::uint64_t terrainSeed = 0;
    glm::dvec2 origin{0.0};                     

    grid::Bounds bounds{glm::ivec2(19200)};
    int population = 0;                                                                    

    bool planetary=false;
    // The global chart origin is fixed. Adjacent planning windows overlap
    // and share the same chart-local coordinates, including keys for saves.
    bool streaming=false;
    glm::ivec2 province{0};
    bool home() const { return id == 0; }
    bool desert() const { return id == kDesertRegion; }
    bool jungle() const { return id == kJungleRegion; }
    grid::Bounds coreBounds() const {
        if (home() || planetary) return {};
        return {glm::max(bounds.halfCells / grid::kTravelScale, glm::ivec2(grid::kWorldCells / 2))};
    }
    glm::dvec2 toWorld(glm::dvec2 local) const { return origin + local; }
    glm::dvec2 toLocal(glm::dvec2 global) const { return global - origin; }
};

using RegionCatalogue = std::array<RegionFrame, kRegionCount>;
RegionCatalogue catalogue(std::uint64_t seed);

// The compact local generators can also be inspected in isolation. For
// gameplay they occupy adjacent, equal-sized ocean charts, aligned to
// every terrain LOD. Coordinates inside a chart stay in local metres.
inline constexpr int kChartHalfCells=40960;
inline constexpr double kChartSpan=2.*kChartHalfCells*grid::kCellSize;
RegionCatalogue planet(std::uint64_t seed);
struct Passage {
    unsigned region;
    glm::dvec2 local;
};
Passage locate(const RegionFrame& from,glm::dvec2 local);

}                   
