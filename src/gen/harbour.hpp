#pragma once

#include "gen/colliders.hpp"
#include "scene.hpp"

namespace gen {

void addHarbours(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);
void harbourColliders(CellColliders& out, const town::Plan& plan);

}  // namespace gen
