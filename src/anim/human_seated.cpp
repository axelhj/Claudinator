// Clips for getting into a car and driving it (human.hpp): Sit (at the wheel), GetIn (from
// standing beside the door, crouching in, to sitting; played backwards to get out) and Reach
// (the right hand to a door handle and pulling it open). Sitting, the origin is the seat's
// cushion: the hips just over it, the feet on a floor 0.2 m lower, well ahead under the dash.
#include "anim/human.hpp"
#include "anim/poser.hpp"

namespace anim {

namespace {

using namespace posing;

// At the wheel: reclined a little, the hands on the rim to either side of its middle.
Pose seated(const Rig& rig, const Build& b) {
    Poser p(rig, b);
    const float s = p.scale();
    p.hips({0.0f, 0.1f * s - p.joint(bone::Hips).y, 0.02f * s}, euler(0.12f));
    p.torso(0.1f, 0.0f, -0.05f);
    for (int side = 0; side < 2; ++side) {
        const glm::vec3 a = p.joint(side == 0 ? bone::FootL : bone::FootR);
        p.leg(side, {a.x * 1.3f, a.y - 0.2f * s, a.z - 0.75f * s}, 0.25f);
        p.arm(side, 1.2f, 0.18f, 0.45f, 0.05f);
    }
    return p.pose;
}

// Halfway in: crouched, leaning in, the left knee lifted over the sill, a hand on the frame.
Pose crouchedIn(const Rig& rig, const Build& b) {
    Poser p(rig, b);
    const float s = p.scale();
    p.hips({0.0f, -0.34f * s, 0.0f}, euler(-0.3f));
    p.torso(0.35f, 0.2f);
    const glm::vec3 l = p.joint(bone::FootL), r = p.joint(bone::FootR);
    p.leg(0, {l.x, l.y + 0.25f * s, l.z - 0.3f * s}, 0.1f);
    p.leg(1, r, 0.0f);
    p.arm(0, 0.8f, 0.2f, 0.6f);
    p.arm(1, 0.5f, 0.1f, 0.5f);
    return p.pose;
}

Pose reaching(const Rig& rig, const Build& b, float pitch, float out, float elbow) {
    Poser p(rig, b);
    p.pose = standing(rig, b);
    p.arm(1, pitch, out, elbow);
    return p.pose;
}

}  // namespace

void addSeatedClips(Rig& rig, const Build& b) {
    const Pose sit = seated(rig, b);
    rig.clips.push_back(makeClip("Sit", {0.0f, 1.0f}, {sit, sit}));
    rig.clips.push_back(makeClip("GetIn", {0.0f, 0.4f, 0.8f}, {standing(rig, b), crouchedIn(rig, b), sit}));
    rig.clips.push_back(makeClip("Reach", {0.0f, 0.2f, 0.45f},
                                 {standing(rig, b), reaching(rig, b, 0.85f, 0.05f, 0.35f), reaching(rig, b, 0.6f, 0.45f, 0.5f)}));
}

}  // namespace anim
