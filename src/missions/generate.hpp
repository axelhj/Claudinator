                                                                                                 
                                                                                              
                                                                                            
                                                                                             
                                                                                                
                                                                                                 
#pragma once

#include "missions/mission.hpp"
#include "plan.hpp"

#include <array>
#include <vector>

namespace missions {

                                                                     
std::vector<int> connectedRoads(const town::RoadNet& net,int townId=0);
                                                                
std::array<int, kSeries> seriesHomes(const town::Plan& plan);
                                      
std::vector<Mission> generateMissions(const town::Plan& plan);
                                                                                
void mapMissions(const std::vector<Mission>& ms, std::vector<std::uint8_t>& rgb, int size, double half);

}                       
