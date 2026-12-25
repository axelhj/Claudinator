                                                                                           
                                                                                            
                                                                                             
                                                             
                                                                                            
                                                                               
                                                                                               
                                                                                                              
                                                                                     
                                             
#pragma once

#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

inline constexpr double kRoadPiece = 8.0;                                                
inline constexpr float kKerbHeight = 0.15f;                                    

double roadHeight(const terrain::Island& island, glm::dvec2 p);
                                                                                           
double deckHeight(const terrain::Island& island, const town::Viaduct& v, double s, glm::dvec2 p);

                                                                        
void addRoads(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod, bool markings = true);

}                  
