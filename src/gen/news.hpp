                                                                                               
                                                                                               
                                                                                          
                             
#pragma once

#include "gen/colliders.hpp"
#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

Placement newsroom(const town::Plan& plan, const town::Station& site, grid::CellCoord cell);
void drawFacility(MeshBuilder& m, const OfficeParams& p, int lod);
std::vector<ColliderBox> stationBoxes(const Placement& p);

} // namespace gen
