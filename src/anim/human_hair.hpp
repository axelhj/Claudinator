                                                                                             
                                                                                       
                                                                                            
                                                                                        
                                                                                           
                                                                                             
#pragma once

#include "anim/human_mesh.hpp"

#include <functional>

namespace anim {

inline constexpr std::uint32_t kHairStrand = 1u << 30;                                          

struct Scalp {
    std::function<glm::vec3(float theta, float phi, float lift)> at;                              
    std::function<Bind(glm::vec3)> bindAt;                                                       
    std::function<float(float theta)> hairline;                                                
    glm::vec3 centre{0.0f}, radii{0.1f};
    float scale = 1.0f;                       
    float hatLine = 2.0f;                                                            
    glm::vec3 tie{0.0f};                                      
};

void hairStrands(SkinBuilder& b, const Look& look, const Scalp& scalp);

}                   
