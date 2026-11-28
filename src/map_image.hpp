// The in-game map's picture of the island (pure): the land shaded by height (water, sand,
// grass, rock, as terrain::debugMap), plots as light blocks, roads by rank (streets thin and
// light, main roads white and wider), the highway orange, brighter where it is up on its
// viaduct. RGBA, `size` pixels a side over the town's square (kMapHalf round the origin; the
// world is far bigger); row 0 is the north (-z) edge.
#pragma once

#include "plan.hpp"

#include <cstdint>
#include <vector>

namespace town {

inline constexpr double kMapHalf = 8192.0;
std::vector<std::uint8_t> mapImage(const Plan& plan, int size);
// The pixel (x right, y down) of world point p, and back.
glm::dvec2 mapPixel(glm::dvec2 p, int size);
glm::dvec2 mapWorld(glm::dvec2 px, int size);

}  // namespace town
