                                                                                               
                                                                                             
                                                                                                
                                                                                          
                                                                
                                                                                            
                                                                                            
                                                                                            
                                                                                         
                                                                                          
#pragma once

#include "gen/plants.hpp"
#include "grid.hpp"
#include "plan.hpp"

#include <vector>

namespace gen {

inline constexpr double kForestPitch = 8.0;                             
inline constexpr float kAncientShare = 0.15f;                                                
inline constexpr double kGroveReach = 160.0, kGroveInto = 70.0;                                    

                                                                                            
struct ForestCover {
    float density = 0.f;
    float opening = 0.f;
    float stream = 0.f;
};

ForestCover canopyAt(const town::Plan& plan, glm::dvec2 p);
glm::vec3 regionalTint(const town::Plan& plan, glm::dvec2 p);
float forestDensity(const town::Plan& plan, glm::dvec2 p);
float canopyCoverage(const town::Plan& plan, glm::dvec2 p);
                                                             
void addForest(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell, int lod);
                                                                                           
inline constexpr glm::vec3 kHeathTint{0.8f, 0.6f, 0.68f};                                  
                                                                                          
void tintGroundCover(std::vector<Vertex>& vertices, const town::Plan& plan, grid::CellCoord cell);

}                  
