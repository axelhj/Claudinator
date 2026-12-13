                                                                                             
#pragma once

#include <glm/glm.hpp>

#include <cstdint>

namespace phys {

                                                                                            
                                                                          
struct FenceDraw {
    float length = 2.4f, height = 1.0f;
    std::uint32_t windowId = 0;
    glm::vec3 color{1.0f};
    glm::dvec3 origin{0.0};
    glm::mat4 rot{1.0f};
};
                                                                          
struct FenceHole {
    glm::dvec3 a{0.0}, b{0.0};
    float height = 1.0f;
};

}                   
