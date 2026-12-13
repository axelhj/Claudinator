                                                                                              
                                                                                         
                                                                                               
                                                                                               
#pragma once

#include "gen/cell.hpp"
#include "gen/plants.hpp"
#include "plan.hpp"

#include <vector>

namespace gen {

inline constexpr double kGrassPitch = 0.8;                                                   

void addGrass(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
              const std::vector<const town::Road*>& roads, const std::vector<Placement>& buildings);

}                  
