// Fences round built plots (pure). Each neighbourhood has a palette of front and back styles
// (picket, iron, low brick wall, hedge or nothing in front; board, hedge, chain-link or picket
// behind), varied per owner in height, colour, gaps and leaning panels. A house plot gets a low
// front fence with a gate gap at its door, and a tall fence along its left side (from the back
// to a few metres short of the front) and its back. Each shared lot line is drawn once: every
// plot draws its left side (its left neighbour's right side), and of two back-to-back plots only
// the one facing +z (or +x) draws the back. Warehouses get chain-link with barbed wire all round
// and a wide gate; downtown and offices are open.
#pragma once

#include "mesh.hpp"
#include "plan.hpp"

namespace gen {

void addPlotFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell,
                   const town::Plot& plot, int lod);

}  // namespace gen
