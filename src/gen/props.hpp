#pragma once

#include "gen/plants.hpp"
#include "gen/placement.hpp"
#include "plan.hpp"

namespace gen {

std::vector<Vertex> propMesh(Model model, int lod);
void placeProps(std::vector<Plant>& plants, const town::Plan& plan, grid::CellCoord cell,
                const std::vector<Placement>& buildings, const std::vector<const town::Road*>& roads);

}
