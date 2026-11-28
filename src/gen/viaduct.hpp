// The highway's structures (pure, thread-safe), per cell like the roads: a cell owns the pieces
// between two stations (road vertices, and every 8 m between) whose middle lies in it, and the
// piers and poles standing in it.
// - Along the whole highway: a Jersey median barrier (open 15 m round its junctions and ends)
//   with a double-armed light pole every 48 m.
// - Over the viaduct stretch: parapets along both edges. Up each ramp the road stands on fill
//   between concrete retaining walls; from abutment to abutment (Viaduct::a0, a1) the deck is
//   open: an edge beam (fascia), a soffit, four girders, and piers (a cap beam on three round
//   columns) at Viaduct::piers.
// - The strait's bridge (Viaduct::bridge) also has two pylons, legs either side of the deck,
//   with stays fanning to the deck edges.
// LOD 2 drops the girders, median, poles, stays and detail (a deep fascia instead, square columns).
// The road surface itself is the road mesh's (road_mesh.cpp, heights from deckHeight).
#pragma once

#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

void addViaducts(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);

}  // namespace gen
