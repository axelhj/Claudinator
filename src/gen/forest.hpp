// Forest (pure, thread-safe): trees on the greenbelts and the wild land off the farms, thinned
// by noise clearings, none on the beach, bare rock, roads or plots. Trees stand on a jittered
// kForestPitch grid in world space, each grid square owned by the cell it lies in, so cells
// agree at their borders. Palms and live oaks near the coast, pines up the mountains, mixed
// patches (broadleaf, live oak, pine) elsewhere; bushes under them near the camera.
#pragma once

#include "gen/plants.hpp"
#include "grid.hpp"
#include "plan.hpp"

#include <vector>

namespace gen {

inline constexpr double kForestPitch = 8.0;  // m; divides the cell size

// Chance in [0, 1] that a forest tree stands at p (roads, plots and buildings not counted).
float forestDensity(const town::Plan& plan, glm::dvec2 p);
// The cell's forest trees (and understorey bushes at LOD 0).
void addForest(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell, int lod);

}  // namespace gen
