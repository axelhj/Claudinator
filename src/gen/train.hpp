                                                                                              
                                                                                              
                                                                                         
                                                                                           
                         
#pragma once

#include "scene.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace gen {

inline constexpr int kTrainCars = 8;
inline constexpr float kCarLength = 25.0f;                    
inline constexpr float kCarGap = 0.6f;                         
inline constexpr float kBogie = 8.8f;                                                  
inline constexpr float kDoorZ = 10.8f;                                                    
inline constexpr float kCarHalfWidth = 1.45f, kCarFloor = 1.25f;

std::vector<Vertex> trainHead(bool detailed = false);
std::vector<Vertex> trainCar(bool pantograph);
std::vector<Vertex> localCab(bool detailed);
inline constexpr float kLocalCabDoor=8.05f;

}                  
