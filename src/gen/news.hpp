                                                                                               
                                                                                               
                                                                                          
                             
#pragma once

#include "gen/colliders.hpp"
#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

void addStation(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);
                                                                                                   
void stationBoxes(std::vector<ColliderBox>& out, const town::Plan& plan, grid::CellCoord cell);

}                  
