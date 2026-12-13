                                                          
#pragma once

#include "material_id.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;                                                                           
    glm::vec3 color;                                                        
    std::uint32_t material;                                      
    std::uint32_t windowId = 0;                                                            
};

struct Surface {
    Material material;
    glm::vec3 tint{1.0f};
};

                                                                              
                                                             
void addQuad(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 u, glm::vec3 v, const Surface& s);
                                                                                       
                                                                                   
void addBox(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 h, const Surface& s,
            bool bottom = true);
