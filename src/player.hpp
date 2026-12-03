// The player's body (pure, no GL): a Jolt CharacterVirtual capsule that walks over the static
// colliders (physics.hpp). Runs by default, sprints or walks on request, jumps from the
// ground, steps up kerbs and low steps, and is stopped by slopes steeper than kMaxSlope.
// Velocity eases toward the wish (no instant turns); the body faces where it moves, or where
// it is told to (aiming).
// Yaw follows Camera's convention: 0 looks along -z, positive turns toward +x.
#pragma once

#include "physics.hpp"

#include <Jolt/Physics/Character/CharacterVirtual.h>

#include <glm/glm.hpp>

namespace phys {

struct PlayerInput {
    glm::vec2 move{0.0f};  // wished direction in world xz, length <= 1
    bool sprint = false, walk = false, jump = false;
    bool face = false;   // turn to faceYaw (aiming) instead of toward the motion
    float faceYaw = 0.0f;
};

class Player {
public:
    static constexpr float kRadius = 0.3f, kHeight = 1.8f;  // capsule, feet to crown
    static constexpr float kWalkSpeed = 1.8f, kRunSpeed = 5.0f, kSprintSpeed = 8.0f;  // m/s
    static constexpr float kJumpSpeed = 5.0f;  // m/s up: about 1.3 m high
    static constexpr float kMaxSlope = 45.0f;  // degrees
    static constexpr float kStepUp = 0.35f;    // m: kerbs and low steps
    static constexpr float kTurnRate = 10.0f;  // rad/s the body turns toward its motion

    Player(World& world, glm::dvec3 feet);
    ~Player();

    // One fixed physics step (before World::step).
    void step(const PlayerInput& in, float dt);
    void teleport(glm::dvec3 feet, glm::vec3 velocity = glm::vec3(0.0f));
    void face(float yaw) { yaw_ = yaw; }

    glm::vec3 feet() const { return glm::vec3(position()); }
    glm::dvec3 position() const;
    // Feet between the last two steps (alpha from World::alpha), for drawing.
    glm::dvec3 drawnPosition(float alpha) const { return glm::mix(previous_, position(), double(alpha)); }
    glm::vec3 drawnFeet(float alpha) const { return glm::vec3(drawnPosition(alpha)); }
    glm::vec3 velocity() const;
    float yaw() const { return yaw_; }
    bool onGround() const;

private:
    World& world_;
    JPH::Ref<JPH::CharacterVirtual> character_;
    glm::dvec3 previous_{0.0};
    glm::vec3 wish_{0.0f};  // eased horizontal velocity the player asks for
    float yaw_ = 0.0f;
};

}  // namespace phys
