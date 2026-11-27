// Plant placement per cell (pure, thread-safe): which trees, bushes and grass stand in a cell,
// as instances of the plant models (gen/plants.hpp). Depends only on (plan, cell, lod).
#pragma once

#include "gen/plants.hpp"
#include "grid.hpp"
#include "plan.hpp"

namespace gen {

// Trees whose crown would reach a building (the cell's or a neighbour's) are shrunk till it
// keeps kCrownGap from the walls, or left out under kMinTreeScale.
Instances plantCell(const town::Plan& plan, grid::CellCoord cell, int lod);

inline constexpr float kCrownGap = 0.5f, kMinTreeScale = 0.45f;
// How far a tree model's crown reaches from its trunk (xz, at scale 1); 0 for other models.
float crownReach(Model m);

}  // namespace gen
