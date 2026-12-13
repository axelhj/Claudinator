                                                                                           
                                                                                          
                                                                                               
                                                                                            
                                                                                             
                                      
#pragma once

#include "anim/rig.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>

namespace anim {

enum class Sex : std::uint8_t { Male, Female };

struct Build {
    Sex sex = Sex::Male;
    float height = 1.8f;                          
    float girth = 1.0f;                                                        
};

namespace bone {
enum : int {
    Root, Hips, Spine, Chest, Neck, Head,
    ShoulderL, UpperArmL, LowerArmL, HandL,
    ShoulderR, UpperArmR, LowerArmR, HandR,
    UpperLegL, LowerLegL, FootL,
    UpperLegR, LowerLegR, FootR,
    Jaw,                                                      
    Count
};
}                   

                                                      
std::array<glm::vec3, bone::Count> humanJoints(const Build& b);

                                                                                       
                                                                                         
                                                                                      
                                               
Rig humanRig(const Build& b);
void addHumanClips(Rig& rig, const Build& b);
void addSeatedClips(Rig& rig, const Build& b);

}                   
