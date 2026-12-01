// Geometry and spot placement on parcels reserved for public parking.
#pragma once

#include "gen/colliders.hpp"

namespace gen {

void addParkingLots(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);
void parkingColliders(CellColliders& out, const town::Plan& plan);
void lotCars(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell);
void lotTrees(std::vector<Plant>& plants, const town::Plan& plan, grid::CellCoord cell);

}  // namespace gen
