// The news station's building (pure, thread-safe; town/news.hpp): brick walls with glass bands
// for the two floors, a glass front door, a red band and a white parapet, and on the flat roof
// a helipad (a dark disc, a white ring and H), a stair hut and a tall aerial. In the cell
// holding the plot's centre.
#pragma once

#include "gen/colliders.hpp"
#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

void addStation(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);
// The building's walls and roof, the parapet, the hut and the aerial's foot as boxes (cell-local).
void stationBoxes(std::vector<ColliderBox>& out, const town::Plan& plan, grid::CellCoord cell);

}  // namespace gen
