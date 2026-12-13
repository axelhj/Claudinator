                                                                                              
                                                                                           
                                                      
                                                                                          
                                          
#pragma once

#include "roads.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

namespace town {

inline constexpr double kTownBelt = 0.6;                                         
inline constexpr double kFarmBelt = 2500.0;

struct Land {
    double cultivation = 1.0;                                                   
    double heath = 0.0;                                                    
};

Land landAt(const terrain::Island& island, const RoadNet& roads, glm::dvec2 p);

}                   
