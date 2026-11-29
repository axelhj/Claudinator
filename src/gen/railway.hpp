// The railway's track in a cell (pure, thread-safe; town/railway.hpp), each 20 m piece in the
// cell of its first point: the formation on a grass bank down to the ground (none in a
// cutting: the ground is carved there) or a concrete box-girder deck with parapets on piers
// (none over a road), the ballast, and up to LOD 1 the rails and the overhead line (contact
// wires, masts with arms every 60 m), at LOD 0 the concrete sleepers; a concrete portal with a
// dark bore at each tunnel mouth. `collide`: only the formation, deck and ballast tops and the
// banks (Play's colliders).
#pragma once

#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

void addRailway(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod, bool collide = false);

}  // namespace gen
