                                                                                          
                                                                                    
                                                                                              
                                                                                       
                                                                                 
#pragma once

#include "gen/cell.hpp"
#include "gen/plants.hpp"
#include "rng.hpp"

#include <vector>

namespace gen {

inline constexpr double kKerbSlot = 6.5;                                       
inline constexpr double kJunctionClear = 10.0;                                              

std::vector<Plant> parkCars(const town::Plan& plan, grid::CellCoord cell,
                            const std::vector<Placement>& buildings);
                                                                                            
                                                                                     
void dropCarsInTrees(std::vector<Plant>& cars, const std::vector<Plant>& plants);

                                                                                      
Model pickModel(Rng& r, bool work);
glm::vec3 pickPaint(Rng& r, Model m);                             

}                  
