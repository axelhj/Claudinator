                                                                                              
                                                                                               
#pragma once

#include "scene.hpp"

#include <glm/glm.hpp>

#include <array>
#include <vector>

namespace gen {

using Out = std::vector<Vertex>;

void push(Out& out, glm::vec3 p, glm::vec3 n, const Surface& s);
                                                     
void tri(Out& out, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 inside, const Surface& s);
                                                                                   
void hexa(Out& out, const std::array<glm::vec3, 8>& c, const Surface& s);
                                                                                              
                                                                                           
struct Panel {
    glm::vec2 root, tip;                             
    glm::vec2 rootZ, tipZ;                  
    float rootT, tipT;
    bool vertical = false;
};
void panel(Out& out, const Panel& p, const Surface& s, bool mirrored = true);
                                     
void rod(Out& out, glm::vec3 a, glm::vec3 b, float w, const Surface& s);
                                                                                           
struct Ring {
    float z, cy, rx, ry, cx = 0.0f;
    float belly = 0.0f; // optional lower radius, independent of the canopy
};
struct Canopy {
    float from, to;
    Surface glass;
    bool cabin = false;
    glm::vec3 panel{}; // half width, upper edge, forward edge
    float liningFrom=from; // ring at or behind the rear bulkhead
};
void tube(Out& out, const std::vector<Ring>& rings, const Surface& s, int seg = 14, const Canopy* canopy = nullptr);
                                                                        
void wheel(Out& out, glm::vec3 c, float r, float w, int segments=10);

}                  
