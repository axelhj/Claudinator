// The highway's viaduct structure (pure, thread-safe), per cell like the roads (a cell owns
// the pieces between two road vertices whose middle lies in it). Up each ramp the road stands on
// fill between concrete retaining walls; from abutment to abutment (Viaduct::a0, a1) the deck is
// open: a fascia down each edge and a soffit under it. The road surface itself is the road
// mesh's (road_mesh.cpp, heights from deckHeight).
#pragma once

#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

void addViaducts(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);

}  // namespace gen
