// Plant placement per cell (pure, thread-safe): which trees, bushes and grass stand in a cell,
// as instances of the plant models (gen/plants.hpp). Depends only on (plan, cell, lod).
#pragma once

#include "gen/plants.hpp"
#include "grid.hpp"
#include "plan.hpp"

namespace gen {

Instances plantCell(const town::Plan& plan, grid::CellCoord cell, int lod);

}  // namespace gen
