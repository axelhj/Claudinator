                                                                                              
                                                                                        
                                                                                         
                                                                                             
                          
                                                                               
#pragma once

#include "physics.hpp"

#include <Jolt/Physics/Character/CharacterVirtual.h>

#include <glm/glm.hpp>

#include <optional>

namespace phys {

struct PlayerInput {
    glm::vec2 move{0.0f};                                              
    bool sprint = false, walk = false, jump = false;
    bool face = false;                                                           
    float faceYaw = 0.0f;
};

class Player : private JPH::CharacterContactListener {
public:
    static constexpr float kRadius = 0.3f, kHeight = 1.8f;                           
    static constexpr float kWalkSpeed = 1.8f, kRunSpeed = 5.0f, kSprintSpeed = 8.0f;        
    static constexpr float kJumpSpeed = 5.0f;                             
    static constexpr float kMaxSlope = 45.0f;            
    static constexpr float kStepUp = 0.35f;                             
    static constexpr float kTurnRate = 10.0f;                                           

    static constexpr float kSwimDepth = 1.30f, kSwimSpeed = 1.9f, kFastSwimSpeed = 3.0f;

    Player(World& world, glm::dvec3 feet);
    ~Player();

                                                   
    void step(const PlayerInput& in, float dt, std::optional<double> surface = {});
    // Collision sweep for externally integrated motion, such as a parachute descent.
    void travel(glm::vec3 velocity, float dt);
    void teleport(glm::dvec3 feet, glm::vec3 velocity = glm::vec3(0.0f));
    void launch(glm::vec3 velocity);
    void face(float yaw) { yaw_ = yaw; }

    glm::vec3 feet() const { return glm::vec3(position()); }
    glm::dvec3 position() const;
                                                                              
    glm::dvec3 drawnPosition(float alpha) const { return glm::mix(previous_, position(), double(alpha)); }
    glm::vec3 drawnFeet(float alpha) const { return glm::vec3(drawnPosition(alpha)); }
    glm::vec3 velocity() const;
    float yaw() const { return yaw_; }
    bool onGround() const;
    bool swimming() const { return swimming_; }
    float swimDistance() const { return swimDistance_; }

private:
    void sweep(float dt);
    void OnContactAdded(const JPH::CharacterVirtual*,const JPH::BodyID& id,const JPH::SubShapeID&,
                        JPH::RVec3Arg,JPH::Vec3Arg,JPH::CharacterContactSettings& settings) override;
    void OnContactPersisted(const JPH::CharacterVirtual* c,const JPH::BodyID& id,const JPH::SubShapeID& sub,
                            JPH::RVec3Arg at,JPH::Vec3Arg n,JPH::CharacterContactSettings& settings) override {
        OnContactAdded(c,id,sub,at,n,settings);
    }
    World& world_;
    JPH::Ref<JPH::CharacterVirtual> character_;
    glm::dvec3 previous_{0.0};
    glm::vec3 wish_{0.0f};                                                  
    float yaw_ = 0.0f;
    bool swimming_ = false;
    float swimDistance_ = 0.0f;
};

}                   
