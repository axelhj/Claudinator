// A person's ragdoll (pure, Jolt): 11 parts on the human rig (anim/human.hpp) - pelvis, chest
// (spine and chest bones), head, upper and lower arms (with the hands), thighs and shins (with
// the feet) - joined by swing-twist limits, the knees and elbows by hinges. Built in the bind
// pose, then put where the animated body is with its velocity. Reads back as world transforms
// of every rig node, so it draws through the same skinned path, and as an animator pose in a
// standing frame for getting up.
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

    // `nodes`: world transforms of every rig node now; `velocity` of the body (m/s).
    Ragdoll(World& world, const anim::Rig& rig, const anim::Build& build, const std::vector<glm::mat4>& nodes,
            glm::vec3 velocity, std::uint64_t tag);
    ~Ragdoll();
    Ragdoll(const Ragdoll&) = delete;
    Ragdoll& operator=(const Ragdoll&) = delete;

    // World transforms of every rig node, from the parts.
    void nodes(std::vector<glm::mat4>& out) const;
    glm::vec3 hips() const;
    // All parts (nearly) still.
    bool resting() const;
    // Lying with the chest up (else face down).
    bool faceUp() const;
    // A frame to stand up in: feet on `groundY` under the hips, yaw (Camera convention) so the
    // rig's lying pose matches: face up = head toward +z (the Death clip's end), face down =
    // head toward -z (GetUpFront's start). Returns the node pose (locals) in that frame.
    anim::Pose standFrame(float groundY, glm::vec3& feet, float& yaw) const;

    int part(JPH::BodyID id) const;  // -1 if not one of ours
    int nearest(glm::vec3 p) const;   // the part whose centre is nearest p
    void push(int part, glm::vec3 impulse);
    void pushAll(glm::vec3 velocityChange);

private:
    World& world_;
    const anim::Rig& rig_;
    JPH::Ref<JPH::Ragdoll> ragdoll_;
};

}  // namespace phys
