// Grass tufts near the camera (pure): LOD 0 cells only, on a jittered kGrassPitch world grid,
// standing exactly on the LOD 0 terrain triangles (gen/terrain_mesh.hpp). None on roads,
// buildings, crop fields, sand or steep rock; thinner in patches. The renderer draws them only
// within kGrassFar of the camera (pbr.vert shrinks them out before that) and casts no shadows.
#pragma once

#include "gen/cell.hpp"
#include "gen/plants.hpp"
#include "plan.hpp"

#include <vector>

namespace gen {

inline constexpr double kGrassPitch = 0.8;  // m; 320 per cell side, overlapping rooted tufts

void addGrass(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
              const std::vector<const town::Road*>& roads, const std::vector<Placement>& buildings);

}  // namespace gen
