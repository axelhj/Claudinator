                                                                                               
                                                                                                         
                                                                                      
#pragma once

#include "gen/fence.hpp"
#include "plan.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace gen {

struct Farmstead {
    glm::dvec2 site, front;                                               
    glm::dvec2 side;                                            
    std::uint64_t seed;
};
std::vector<Farmstead> farmsteadsIn(const town::Plan& plan, grid::CellCoord cell);

void addRuralFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod,
                    std::vector<FencePanel>* panels = nullptr, const fire::Cell* damage = nullptr);

}                  
