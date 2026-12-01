// Procedural people (pure, unit-tested): a human skeleton sized from a Build (sex, height,
// girth) with its own clips, in place of a loaded rig. Character space as anim::Rig after
// fitting: feet on y = 0, facing -z, so the character's right is +x. The bind pose stands with
// the arms hanging down; every rest rotation is the identity, so a bone's local rotation is
// about the character's axes: +x pitches a hanging limb forward, +z swings a right limb out.
// The body mesh is in human_mesh.hpp.
#pragma once

#include "anim/rig.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>

namespace anim {

enum class Sex : std::uint8_t { Male, Female };

struct Build {
    Sex sex = Sex::Male;
    float height = 1.8f;  // feet to crown, metres
    float girth = 1.0f;   // widths and depths x this (0.85 slim .. 1.25 heavy)
};

namespace bone {
enum : int {
    Root, Hips, Spine, Chest, Neck, Head,
    ShoulderL, UpperArmL, LowerArmL, HandL,
    ShoulderR, UpperArmR, LowerArmR, HandR,
    UpperLegL, LowerLegL, FootL,
    UpperLegR, LowerLegR, FootR,
    Jaw,  // under Head, last so the others keep their indices
    Count
};
}  // namespace bone

// Joint positions in the bind pose (character space).
std::array<glm::vec3, bone::Count> humanJoints(const Build& b);

// Skeleton (one joint per bone, named like the robot's where the Animator looks: Hips,
// Shoulder.R, Hand.R) with clips Idle, Walking, Running, Jump, Aim, Death and GetUpFront
// (human_clips.cpp), and Sit, GetIn and Reach (human_seated.cpp: in and out of cars).
// No vertices: add humanMesh (human_mesh.hpp).
Rig humanRig(const Build& b);
void addHumanClips(Rig& rig, const Build& b);
void addSeatedClips(Rig& rig, const Build& b);

}  // namespace anim
