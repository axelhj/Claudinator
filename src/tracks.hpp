                                                                                               
                                                                                             
                                                                                          
                                                                                           
                                                                                            
#pragma once

#include "fields.hpp"
#include "neighbourhood.hpp"
#include "roads.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace town {

inline constexpr double kTrackHalf = 1.3;                                               

struct Track {
    int farmI = 0, farmJ = 0;
    std::vector<glm::dvec2> pts;                                              
    glm::dvec2 lo{0.0}, hi{0.0};                  
};

                                                                                             
                                                                                
inline constexpr double kFarmReach = 1200.0;
bool hasFarmstead(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                  const RoadNet& roads, const Farm& f);

std::vector<Track> buildTracks(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                               const RoadNet& roads);

                                                                                            
                                              
double trackDistance(const std::vector<Track>& tracks, glm::dvec2 p, double within = 50.0);

}                   
