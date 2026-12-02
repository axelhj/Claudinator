// The in-game map's picture of the land (pure): the land shaded by height (water, sand,
// grass, rock, as terrain::debugMap), plots as light blocks, roads by rank (streets thin and
// light, main roads white and wider). The highways are lines drawn over it at their true width
// at any zoom (mapHighways): orange, brighter where up on a viaduct. RGBA, `size` pixels a side over a square `half` each way round the origin: the
// town's (kMapHalf) or the whole world's (kWorldMapHalf: the other towns, the highways
// between them); row 0 is the north (-z) edge.
#pragma once

#include "grid.hpp"
#include "plan.hpp"

#include <cstdint>
#include <vector>

namespace town {

inline constexpr double kMapHalf = 8192.0;
inline constexpr double kWorldMapHalf = grid::kWorldHalf;
std::vector<std::uint8_t> mapImage(const Plan& plan, int size, double half = kMapHalf, glm::dvec2 origin = glm::dvec2(0));
struct MapLine {
    glm::dvec2 a{0.0}, b{0.0};
    double width = 0.0;  // m
    bool deck = false;   // up on a viaduct
};
std::vector<MapLine> mapHighways(const Plan& plan);
// The pixel (x right, y down) of world point p, and back.
glm::dvec2 mapPixel(glm::dvec2 p, int size, double half = kMapHalf);
glm::dvec2 mapWorld(glm::dvec2 px, int size, double half = kMapHalf);

}  // namespace town
