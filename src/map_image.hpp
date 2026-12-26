                                                                                        
                                                                                             
                                                                                               
                                                                                                                                                    
                                                                                       
                                               
#pragma once

#include "grid.hpp"
#include "plan.hpp"

#include <cstdint>
#include <vector>

namespace town {

inline constexpr double kMapHalf = 8192.0;
inline constexpr double kWorldMapHalf = grid::kWorldHalf;
std::vector<std::uint8_t> mapImage(const Plan& plan, int size, double half = kMapHalf, glm::dvec2 origin = glm::dvec2(0));
struct VillageMarker {
    glm::dvec2 at;
    float radius;
};
std::vector<VillageMarker> villageMarkers(const Plan& plan, glm::dvec2 lo, glm::dvec2 hi);

struct MapLine {
    glm::dvec2 a{0.0}, b{0.0};
    double width = 0.0;      
    bool deck = false;                     
};
std::vector<MapLine> mapHighways(const Plan& plan);
                                                          
glm::dvec2 mapPixel(glm::dvec2 p, int size, double half = kMapHalf);
glm::dvec2 mapWorld(glm::dvec2 px, int size, double half = kMapHalf);

}                   
