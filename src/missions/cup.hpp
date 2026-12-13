                                                                                              
                                                                                           
                                                                           
#pragma once

#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace missions {

inline std::vector<glm::vec2> cupProfile() {
    std::vector<glm::vec2> p = {
        {0.30f, 0.00f}, {0.30f, 0.06f}, {0.24f, 0.07f}, {0.24f, 0.13f},                      
        {0.16f, 0.15f}, {0.06f, 0.20f}, {0.05f, 0.30f},                                       
        {0.10f, 0.34f}, {0.05f, 0.38f}, {0.06f, 0.44f}};                            
                                                                           
    for (int i = 1; i <= 10; ++i) {
        const float a = 1.5708f * float(i) / 10.0f;
        p.push_back({0.06f + 0.30f * std::sin(a), 0.44f + 0.52f * (1.0f - std::cos(a))});
    }
    p.push_back({0.38f, 1.0f});
    return p;
}

}                       
