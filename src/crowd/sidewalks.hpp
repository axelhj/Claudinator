                                                                                             
                                                                                             
                                                                                              
                                                                                            
                                                                                              
                                                                           
#pragma once

#include "plan.hpp"
#include "traffic/lanes.hpp"

namespace crowd {

inline constexpr float kWalkSpeed = 1.4f;                               

traffic::Lanes buildSidewalks(const town::Plan& plan, const town::RoadView* view = nullptr);

                                                                                              
                                                                                            
                                                               
float footfall(const town::Plan& plan, glm::dvec2 p);

}                    
