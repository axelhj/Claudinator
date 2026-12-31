                                                                                                
                                                                                           
#pragma once

#include <glm/glm.hpp>

#include <cmath>

namespace traffic {

struct Obstacle {
    glm::vec2 pos{0.0f}, forward{0.0f, 1.0f}, vel{0.0f};
    float halfLength = 0.4f, halfWidth = 0.4f;
    float y = 0.0f;
    bool playerDriven = false;
};

inline constexpr float kLevel = 3.0f;
inline bool sameLevel(float a, float b) { return std::abs(a - b) < kLevel; }

}                      
