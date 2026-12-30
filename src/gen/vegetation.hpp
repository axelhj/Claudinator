                                                                                               
                                                                                        
#pragma once

#include "gen/plants.hpp"
#include "grid.hpp"
#include "plan.hpp"

namespace gen {

                                                                                            
                                                                   
Instances plantCell(const town::Plan& plan, grid::CellCoord cell, int lod);

// The same near trees, bushes, cars and props without visual ground cover.
Instances collisionPlants(const town::Plan& plan,grid::CellCoord cell);

inline constexpr float kCrownGap = 0.5f, kMinTreeScale = 0.45f;
                                                                                            
float crownReach(Model m);
float matureScale(Model model, float metres);

}                  
