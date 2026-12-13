                                                                                              
                                                                                       
                                                                                            
                                                                                            
                                                                                               
                                                                                               
                            
#pragma once

#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

void addRailway(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod, bool collide = false);

}                  
