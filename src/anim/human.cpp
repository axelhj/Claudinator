#include "anim/human.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace anim {

namespace {

constexpr int kParent[bone::Count] = {
    -1,         bone::Root,      bone::Hips,      bone::Spine,     bone::Chest, bone::Neck,
    bone::Chest, bone::ShoulderL, bone::UpperArmL, bone::LowerArmL,
    bone::Chest, bone::ShoulderR, bone::UpperArmR, bone::LowerArmR,
    bone::Hips, bone::UpperLegL, bone::LowerLegL,
    bone::Hips, bone::UpperLegR, bone::LowerLegR,
    bone::Head};

constexpr const char* kNames[bone::Count] = {
    "Root",       "Hips",       "Spine",      "Chest",  "Neck",   "Head",
    "Shoulder.L", "UpperArm.L", "LowerArm.L", "Hand.L",
    "Shoulder.R", "UpperArm.R", "LowerArm.R", "Hand.R",
    "UpperLeg.L", "LowerLeg.L", "Foot.L",
    "UpperLeg.R", "LowerLeg.R", "Foot.R",
    "Jaw"};

}  // namespace

std::array<glm::vec3, bone::Count> humanJoints(const Build& b) {
    // Heights as fractions of the stature (a ~7.5-head figure); widths in metres at 1.8 m.
    const float h = b.height, s = b.height / 1.8f;
    const bool f = b.sex == Sex::Female;
    const float w = s * std::sqrt(b.girth);  // skeleton widths grow less than flesh
    const float shoulder = (f ? 0.168f : 0.188f) * w, hip = (f ? 0.092f : 0.088f) * w;
    std::array<glm::vec3, bone::Count> j{};
    j[bone::Root] = {0.0f, 0.0f, 0.0f};
    j[bone::Hips] = {0.0f, 0.52f * h, 0.0f};
    j[bone::Spine] = {0.0f, 0.59f * h, 0.005f * s};
    j[bone::Chest] = {0.0f, 0.69f * h, 0.01f * s};
    j[bone::Neck] = {0.0f, 0.835f * h, 0.012f * s};
    j[bone::Head] = {0.0f, 0.885f * h, 0.0f};
    j[bone::Jaw] = {0.0f, 0.924f * h, 0.015f * s};  // the hinge, under the ears
    for (int side = 0; side < 2; ++side) {
        const float x = side == 0 ? -1.0f : 1.0f;  // left is -x
        const int o = side == 0 ? 0 : bone::ShoulderR - bone::ShoulderL;
        j[bone::ShoulderL + o] = {x * 0.03f * s, 0.81f * h, 0.01f * s};
        j[bone::UpperArmL + o] = {x * shoulder, 0.815f * h, 0.012f * s};
        j[bone::LowerArmL + o] = {x * (shoulder + 0.018f * s), 0.629f * h, 0.018f * s};
        j[bone::HandL + o] = {x * (shoulder + 0.03f * s), 0.483f * h, 0.0f};
        const int l = side == 0 ? 0 : bone::UpperLegR - bone::UpperLegL;
        j[bone::UpperLegL + l] = {x * hip, 0.5f * h, 0.0f};
        j[bone::LowerLegL + l] = {x * hip, 0.285f * h, 0.0f};
        j[bone::FootL + l] = {x * hip, 0.045f * h, 0.0f};
    }
    return j;
}

Rig humanRig(const Build& b) {
    const std::array<glm::vec3, bone::Count> j = humanJoints(b);
    Rig rig;
    for (int i = 0; i < bone::Count; ++i) {
        Node n;
        n.name = kNames[i];
        n.parent = kParent[i];
        n.rest.t = kParent[i] >= 0 ? j[std::size_t(i)] - j[std::size_t(kParent[i])] : j[std::size_t(i)];
        rig.nodes.push_back(n);
        rig.joints.push_back({i, glm::translate(glm::mat4(1.0f), -j[std::size_t(i)])});
    }
    addHumanClips(rig, b);
    return rig;
}

}  // namespace anim
