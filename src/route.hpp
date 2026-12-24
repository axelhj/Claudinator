                                                                                                
                                                                                           
                                                                                          
                                                                                             
                                                                                           
                                                                                               
                                                                                          
                                                                                       
                                
#pragma once

#include "terrain.hpp"

#include <glm/glm.hpp>

#include <functional>
#include <vector>

namespace town {

inline constexpr double kRoutePitch = 120.0;
inline constexpr double kRouteMargin = 2500.0;
inline constexpr double kRouteMaxSlope = 0.11;                       
inline constexpr double kRouteCorner = 160.0;

struct Wind {
    double amp = 0.0, wave = 0.0;      
};
inline constexpr Wind kHighwayWind{28.0, 380.0}, kCountryWind{42.0, 260.0};

                                                                           
std::vector<glm::dvec2> routeOverLand(const terrain::Island& island, glm::dvec2 a, glm::dvec2 b,
                                      const std::function<double(glm::dvec2)>& penalty, double maxSlope = kRouteMaxSlope,
                                      Wind wind = {}, double margin = kRouteMargin);

}                   
