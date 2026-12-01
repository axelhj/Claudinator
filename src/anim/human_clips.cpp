// Clips for humanRig, authored in code: key poses with the legs solved by two-bone IK so the
// feet stay planted. The gaits keep the torso upright and the arms calm (asked after stage
// 16: the robot's walk swung them a lot); the hips sink only as far as the stride needs.
#include "anim/human.hpp"
#include "anim/poser.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace anim {

namespace {

using namespace posing;

struct Gait {
    float duration;      // s per cycle (two steps)
    float stance;        // fraction of the cycle a foot is down
    float front, back;   // ankle ahead of / behind the hip at touch-down / toe-off (m at 1.8 m)
    float lift;          // swing height (m)
    float toeOff;        // foot pitch at toe-off (rad, toes down)
    float reach;         // fraction of the leg's length the stance leg may stretch to
    float sink;          // hips held this much below rest at most (m)
    float lean, twist, pelvisYaw, sway;
    float armSwing, armOut, elbow, elbowSwing;
};

constexpr Gait kWalk{0.95f, 0.6f, 0.33f, 0.37f, 0.07f, 0.45f, 1.0f, 0.03f, 0.03f, 0.05f, 0.06f, 0.015f,
                     0.17f, 0.07f, 0.22f, 0.15f};
constexpr Gait kRun{0.7f, 0.38f, 0.28f, 0.52f, 0.26f, 0.7f, 0.95f, 0.07f, 0.14f, 0.09f, 0.08f, 0.005f,
                    0.45f, 0.12f, 1.35f, 0.25f};

Clip gaitClip(const Rig& rig, const Build& b, const Gait& g, const char* name) {
    constexpr int kKeys = 32;
    Poser probe(rig, b);
    const float s = probe.scale(), ankleY = probe.joint(bone::FootL).y, ball = 0.13f * s;
    struct Foot {
        float fwd, y, pitch;
        bool down;
    };
    const auto foot = [&](float phase) {
        Foot f{};
        if (phase < g.stance) {
            const float u = phase / g.stance;
            f.fwd = (g.front - (g.front + g.back) * u) * s;
            f.pitch = 0.25f * (1.0f - smooth(u / 0.15f)) - g.toeOff * smooth((u - 0.6f) / 0.4f);
            f.down = true;
        } else {
            const float u = (phase - g.stance) / (1.0f - g.stance);
            f.fwd = (-g.back + (g.front + g.back) * smooth(u)) * s;
            f.pitch = -g.toeOff + (g.toeOff + 0.25f) * smooth(u * 1.2f);
            f.down = false;
        }
        f.y = ankleY + ball * std::sin(std::max(-f.pitch, 0.0f)) +
              (f.down ? 0.0f : g.lift * s * std::sin(kPi * (phase - g.stance) / (1.0f - g.stance)));
        return f;
    };
    // Hip height: as high as the planted feet allow, smoothed round the cycle.
    std::vector<float> hipY(kKeys);
    const float rest = probe.joint(bone::Hips).y, above = probe.hipAboveJoint();
    for (int k = 0; k < kKeys; ++k) {
        const float phase = float(k) / kKeys;
        float y = rest - g.sink * s * 0.5f;  // in the air: a little up
        for (int side = 0; side < 2; ++side) {
            const Foot f = foot(std::fmod(phase + 0.5f * float(side), 1.0f));
            if (!f.down) continue;
            const float l = g.reach * probe.legLength();
            y = std::min(y, f.y + std::sqrt(std::max(l * l - f.fwd * f.fwd, 0.01f)) + above);
        }
        hipY[std::size_t(k)] = std::min(y, rest - g.sink * s);
    }
    for (int pass = 0; pass < 3; ++pass) {
        const std::vector<float> h = hipY;
        for (int k = 0; k < kKeys; ++k)
            hipY[std::size_t(k)] = 0.25f * h[std::size_t((k + kKeys - 1) % kKeys)] + 0.5f * h[std::size_t(k)] +
                                   0.25f * h[std::size_t((k + 1) % kKeys)];
    }
    std::vector<float> times;
    std::vector<Pose> poses;
    for (int k = 0; k <= kKeys; ++k) {
        const float phase = float(k % kKeys) / kKeys, c = std::cos(2.0f * kPi * phase);
        Poser p(rig, b);
        // Left heel strikes at 0: the left hip forward (pelvis yaw < 0), weight shifts left.
        p.hips({-g.sway * s * c, hipY[std::size_t(k % kKeys)] - rest, 0.0f},
               euler(-0.4f * g.lean, -g.pelvisYaw * c));
        p.torso(g.lean, g.twist * c + g.pelvisYaw * c);
        for (int side = 0; side < 2; ++side) {
            const Foot f = foot(std::fmod(phase + 0.5f * float(side), 1.0f));
            const glm::vec3 a = p.joint(side == 0 ? bone::FootL : bone::FootR);
            p.leg(side, {a.x, f.y, a.z - f.fwd}, f.pitch);
            // The arm swings with the other leg.
            const float swing = (side == 0 ? -1.0f : 1.0f) * c;
            p.arm(side, g.armSwing * swing, g.armOut, g.elbow + g.elbowSwing * std::max(swing, 0.0f));
        }
        times.push_back(g.duration * float(k) / kKeys);
        poses.push_back(p.pose);
    }
    return makeClip(name, times, poses);
}

Clip idleClip(const Rig& rig, const Build& b) {
    constexpr int kKeys = 16;
    constexpr float kDuration = 4.0f;
    std::vector<float> times;
    std::vector<Pose> poses;
    for (int k = 0; k <= kKeys; ++k) {
        const float a = 2.0f * kPi * float(k % kKeys) / kKeys;
        times.push_back(kDuration * float(k) / kKeys);
        poses.push_back(standing(rig, b, std::sin(2.0f * a), 0.012f * std::sin(a)));
    }
    return makeClip("Idle", times, poses);
}

// A leg's ankle from where it stands (m at 1.8 m tall): fwd ahead, lift up, toes pitch.
struct LegAt {
    float fwd = 0.0f, lift = 0.0f, toes = 0.0f;
};

// A pose of the lunge: the left leg in front, the right behind, the arms against the legs (the
// right arm forward). Hips `down`, body leaning `lean` forward.
Pose lungePose(const Rig& rig, const Build& b, float down, float lean, LegAt front, LegAt rear,
               float armFront, float armBack, float elbow) {
    Poser p(rig, b);
    const float s = p.scale();
    p.hips({0.0f, -down * s, 0.0f}, euler(-lean));
    p.torso(0.5f * lean, 0.0f);
    for (int side = 0; side < 2; ++side) {
        const LegAt l = side == 0 ? front : rear;
        const glm::vec3 a = p.joint(side == 0 ? bone::FootL : bone::FootR);
        p.leg(side, {a.x, a.y + l.lift * s, a.z - l.fwd * s}, l.toes);
        p.arm(side, side == 1 ? armFront : armBack, 0.12f, elbow);
    }
    return p.pose;
}

// The lunge through the air, keyed by phase (s = phase): 0 just off the ground (the right leg
// pushing off behind, the left knee driving up), 0.5 the top (a full stride), 1 coming down
// (the left leg reaching to land on, the right trailing). The Animator picks the phase from the
// vertical speed.
Clip leapClip(const Rig& rig, const Build& b) {
    return makeClip("Leap", {0.0f, 0.5f, 1.0f},
                    {lungePose(rig, b, 0.0f, 0.18f, {0.22f, 0.28f, -0.1f}, {-0.38f, 0.04f, -0.6f}, 0.7f, -0.6f, 0.4f),
                     lungePose(rig, b, 0.0f, 0.12f, {0.42f, 0.38f, 0.0f}, {-0.46f, 0.42f, -0.4f}, 0.9f, -0.8f, 0.5f),
                     lungePose(rig, b, 0.0f, 0.06f, {0.38f, 0.06f, 0.25f}, {-0.3f, 0.26f, -0.3f}, 0.4f, -0.4f, 0.35f)});
}

// Take-off ends at 0.3 s (the lunge's first pose), landing from 0.5 (its last pose: on the
// front foot), standing at 0.71 (Animator's times).
Clip jumpClip(const Rig& rig, const Build& b) {
    const auto stand = [&] { return lungePose(rig, b, 0.01f, 0.0f, {}, {}, 0.03f, 0.03f, 0.12f); };
    return makeClip("Jump", {0.0f, 0.15f, 0.3f, 0.5f, 0.6f, 0.71f},
                    {stand(),
                     // a crouch, the right foot a little back to push off, arms back
                     lungePose(rig, b, 0.18f, 0.3f, {0.05f, 0.0f, 0.0f}, {-0.15f, 0.0f, -0.3f}, -0.4f, -0.5f, 0.3f),
                     lungePose(rig, b, 0.0f, 0.18f, {0.22f, 0.28f, -0.1f}, {-0.38f, 0.04f, -0.6f}, 0.7f, -0.6f, 0.4f),
                     lungePose(rig, b, 0.0f, 0.06f, {0.38f, 0.06f, 0.25f}, {-0.3f, 0.26f, -0.3f}, 0.4f, -0.4f, 0.35f),
                     // on the front foot, absorbing, the rear one coming through
                     lungePose(rig, b, 0.16f, 0.22f, {0.3f, 0.0f, 0.0f}, {-0.2f, 0.12f, -0.4f}, 0.3f, -0.2f, 0.3f),
                     stand()});
}

// The right arm held out straight ahead (the Animator blends it on the arm only).
Clip aimClip(const Rig& rig, const Build& b) {
    Poser p(rig, b);
    p.arm(1, 1.52f, -0.06f, 0.03f, 0.05f);
    p.rot(bone::HandR, euler(0.0f));
    return makeClip("Aim", {0.0f, 1.0f}, {p.pose, p.pose});
}

// Knees give, sits down backwards, lies on its back (head to +z, feet to -z).
Clip deathClip(const Rig& rig, const Build& b) {
    std::vector<Pose> poses{standing(rig, b)};
    {
        Poser p(rig, b);
        const float s = p.scale();
        p.hips({0.0f, -0.28f * s, 0.06f * s}, euler(0.2f));
        p.torso(-0.1f, 0.0f, 0.2f);
        p.feet(0.04f);
        p.arm(0, 0.4f, 0.5f, 0.4f);
        p.arm(1, 0.3f, 0.6f, 0.3f);
        poses.push_back(p.pose);
    }
    {
        Poser p(rig, b);
        const float s = p.scale(), rest = p.joint(bone::Hips).y;
        p.hips({0.0f, 0.17f * s - rest, 0.22f * s}, euler(0.6f));
        p.torso(0.1f, 0.0f);
        for (int side = 0; side < 2; ++side) {
            const glm::vec3 a = p.joint(side == 0 ? bone::FootL : bone::FootR);
            p.leg(side, {a.x * 1.4f, a.y, a.z - 0.35f * s}, 0.2f);
        }
        p.arm(0, -0.4f, 0.6f, 0.3f);
        p.arm(1, -0.5f, 0.5f, 0.3f);
        poses.push_back(p.pose);
    }
    {
        Poser p(rig, b);
        const float s = p.scale(), rest = p.joint(bone::Hips).y;
        p.hips({0.0f, 0.11f * s - rest, 0.45f * s}, euler(1.52f));
        p.torso(-0.05f, 0.0f, 0.15f);
        p.rot(bone::UpperLegL, euler(0.05f, 0.0f, -0.08f));
        p.rot(bone::UpperLegR, euler(0.02f, 0.0f, 0.1f));
        p.rot(bone::LowerLegL, euler(-0.1f));
        p.rot(bone::LowerLegR, euler(-0.05f));
        p.rot(bone::FootL, euler(-0.9f));
        p.rot(bone::FootR, euler(-1.0f));
        p.arm(0, 0.1f, 0.9f, 0.3f);
        p.arm(1, 0.2f, 0.7f, 0.4f);
        poses.push_back(p.pose);
    }
    return makeClip("Death", {0.0f, 0.35f, 0.7f, 1.2f}, poses);
}

// From lying face down (head to -z): push up, crawl onto the knees, a foot forward, stand.
Clip getUpFrontClip(const Rig& rig, const Build& b) {
    std::vector<Pose> poses;
    const auto key = [&](float hipY, float hipZ, float pitch, float thighL, float shinL, float thighR, float shinR,
                         float arms, float elbow) {
        Poser p(rig, b);
        const float s = p.scale(), rest = p.joint(bone::Hips).y;
        p.hips({0.0f, hipY * s - rest, hipZ * s}, euler(-pitch));
        p.torso(0.0f, 0.0f, std::min(pitch, 1.0f) * 0.6f);
        p.rot(bone::UpperLegL, euler(thighL));
        p.rot(bone::LowerLegL, euler(shinL));
        p.rot(bone::UpperLegR, euler(thighR));
        p.rot(bone::LowerLegR, euler(shinR));
        p.rot(bone::FootL, euler(-0.6f));
        p.rot(bone::FootR, euler(-0.6f));
        p.arm(0, arms, 0.25f, elbow);
        p.arm(1, arms, 0.25f, elbow);
        poses.push_back(p.pose);
    };
    key(0.12f, -0.45f, 1.52f, 0.0f, -0.1f, 0.0f, -0.1f, 0.4f, 1.6f);    // 0: prone, hands by the shoulders
    key(0.3f, -0.3f, 1.25f, 0.2f, -0.3f, 0.2f, -0.3f, 1.25f, 0.1f);     // 0.5: pushed up
    key(0.47f, -0.05f, 0.35f, 0.35f, -1.6f, 0.35f, -1.6f, 0.6f, 0.3f);  // 1.0: on the knees
    key(0.5f, 0.0f, 0.25f, 1.6f, -1.5f, 0.25f, -1.55f, 0.4f, 0.4f);     // 1.4: a foot forward
    poses.push_back(standing(rig, b));                                   // 1.9: up
    return makeClip("GetUpFront", {0.0f, 0.5f, 1.0f, 1.4f, 1.9f}, poses);
}

}  // namespace

void addHumanClips(Rig& rig, const Build& b) {
    rig.clips.push_back(idleClip(rig, b));
    rig.clips.push_back(gaitClip(rig, b, kWalk, "Walking"));
    rig.clips.push_back(gaitClip(rig, b, kRun, "Running"));
    rig.clips.push_back(jumpClip(rig, b));
    rig.clips.push_back(leapClip(rig, b));
    rig.clips.push_back(aimClip(rig, b));
    rig.clips.push_back(deathClip(rig, b));
    rig.clips.push_back(getUpFrontClip(rig, b));
    addSeatedClips(rig, b);
}

}  // namespace anim
