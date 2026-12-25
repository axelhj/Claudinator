                                                                                              
                                                                                               
                                                                                              
                                                                                              
                                                                                             
                                 
#pragma once

#include "anim/human.hpp"
#include "physics.hpp"

#include <Jolt/Physics/Ragdoll/Ragdoll.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace phys {

class Ragdoll {
public:
    static constexpr int kParts = 11;

                                                                                     
    Ragdoll(World& world, const anim::Rig& rig, const anim::Build& build, const std::vector<glm::mat4>& nodes,
            glm::vec3 velocity, std::uint64_t tag, glm::dvec3 origin = glm::dvec3(0));
    ~Ragdoll();
    Ragdoll(const Ragdoll&) = delete;
    Ragdoll& operator=(const Ragdoll&) = delete;

                                                          
    void nodes(std::vector<glm::mat4>& out, glm::dvec3 origin = glm::dvec3(0)) const;
    glm::dvec3 preciseHips() const;
    glm::vec3 hips() const;
                                
    bool resting() const;
                                                
    bool faceUp() const;
                                                                                               
                                                                                             
                                                                                         
    anim::Pose standFrame(float groundY, glm::vec3& feet, float& yaw, glm::dvec3 origin = glm::dvec3(0)) const;

    int part(JPH::BodyID id) const;                          
    int nearest(glm::vec3 p) const;                                        
    void push(int part, glm::vec3 impulse);
    void tumble(glm::vec3 omega);
    float fallSpeed() const;
    void pushAll(glm::vec3 velocityChange);

private:
    World& world_;
    const anim::Rig& rig_;
    JPH::Ref<JPH::Ragdoll> ragdoll_;
};

}                   
