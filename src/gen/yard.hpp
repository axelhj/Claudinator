                                                                                             
                                                                                
                                                                                               
                                                                                                
                                                                                               
                                                                                              
                                                                                                                         
                                                  
#pragma once

#include "gen/fence.hpp"
#include "plan.hpp"

namespace gen {

void addPlotFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell,
                   const town::Plot& plot, int lod, std::vector<FencePanel>* panels = nullptr, float gateX = 0.f, glm::vec2 drive = {});
void addCellFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod,
                   std::vector<FencePanel>* panels = nullptr);

}                  
