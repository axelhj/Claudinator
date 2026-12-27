                                                                                                
                                                                                           
                                                                                          
                                                                                             
                                                                                           
                                                                                               
                                                                                          
                                                                                       
                                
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
    double amp = 0.0, wave = 0.0, bendRadius = 0.0;
};
inline constexpr Wind kHighwayWind{28.0, 380.0, 60.0}, kCountryWind{42.0, 260.0};

                                                                           
void fitMotorwayEnds(std::vector<glm::dvec2>& path, const terrain::Island& island, double width,
                     const std::function<bool(glm::dvec2, glm::dvec2)>& allowed);

std::vector<glm::dvec2> routeOverLand(const terrain::Island& island, glm::dvec2 a, glm::dvec2 b,
                                      const std::function<double(glm::dvec2)>& penalty, double maxSlope = kRouteMaxSlope,
                                      Wind wind = {}, double margin = kRouteMargin);

}                   
