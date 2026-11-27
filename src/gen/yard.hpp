// Fences round plots (pure): every residential and industrial plot in a cell, built or empty
// (not on the beach). Each neighbourhood has a palette of front and back styles
// (picket, iron, low brick wall, hedge or nothing in front; board, hedge, chain-link or picket
// behind), varied per owner in height, colour, gaps and leaning panels. A house plot gets a low
// front fence with a gate gap at its door, and a tall fence along its left side (from the back
// to a few metres short of the front), its right side and its back; a side line shared with a
// touching neighbour (Plot::shared) is drawn by the neighbour only. Warehouses get chain-link with barbed wire all round
// and a wide gate; downtown and offices are open.
#pragma once

#include "gen/fence.hpp"
#include "plan.hpp"

namespace gen {

void addPlotFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell,
                   const town::Plot& plot, int lod, std::vector<FencePanel>* panels = nullptr);
void addCellFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod,
                   std::vector<FencePanel>* panels = nullptr);

}  // namespace gen
