// Clips for humanRig, authored in code: key poses with the legs solved by two-bone IK so the
// feet stay planted. The gaits keep the torso upright and the arms calm (asked after stage
// 16: the robot's walk swung them a lot); the hips sink only as far as the stride needs.
#include "anim/human.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace anim {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
const glm::vec3 kX(1, 0, 0), kY(0, 1, 0), kZ(0, 0, 1);

float smooth(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

glm::quat euler(float pitch, float yaw = 0.0f, float roll = 0.0f) {
    return glm::angleAxis(yaw, kY) * glm::angleAxis(pitch, kX) * glm::angleAxis(roll, kZ);
}

// Authors one pose on the skeleton.
class Poser {
public:
    Poser(const Rig& rig, const Build& b) : pose(restPose(rig)), j_(humanJoints(b)), s_(b.height / 1.8f) {
        thigh_ = glm::length(j_[bone::LowerLegL] - j_[bone::UpperLegL]);
        shin_ = glm::length(j_[bone::FootL] - j_[bone::LowerLegL]);
    }
    Pose pose;

    float scale() const { return s_; }
    float legLength() const { return thigh_ + shin_; }
    glm::vec3 joint(int b) const { return j_[std::size_t(b)]; }
    float hipAboveJoint() const { return j_[bone::Hips].y - j_[bone::UpperLegL].y; }

    void rot(int b, glm::quat q) { pose[std::size_t(b)].r = q; }
    // The pelvis: moved from its rest place by `offset`, turned by `r`.
    void hips(glm::vec3 offset, glm::quat r) {
        pose[bone::Hips].t = j_[bone::Hips] + offset;
        pose[bone::Hips].r = r;
    }
    // Spine, chest and head: lean forward (+), twist toward +x, the head kept level and ahead.
    void torso(float lean, float twist, float headPitch = 0.0f) {
        const glm::quat hips = pose[bone::Hips].r;
        rot(bone::Spine, euler(-0.5f * lean, 0.5f * twist));
        rot(bone::Chest, euler(-0.5f * lean, 0.5f * twist));
        // Head: undo the twist and the pelvis' yaw, keep looking ahead.
        const float hipYaw = glm::yaw(hips);
        rot(bone::Neck, euler(0.3f * lean + 0.4f * headPitch, -0.5f * (twist + hipYaw)));
        rot(bone::Head, euler(0.4f * lean + 0.6f * headPitch, -0.5f * (twist + hipYaw)));
    }
    // An arm (0 left, 1 right): forward swing, out from the body, elbow bend.
    void arm(int side, float pitch, float out, float elbow, float clavicle = 0.0f) {
        const float x = side == 0 ? -1.0f : 1.0f;
        const int o = side == 0 ? 0 : bone::ShoulderR - bone::ShoulderL;
        rot(bone::ShoulderL + o, euler(0.0f, 0.0f, x * clavicle));
        rot(bone::UpperArmL + o, euler(pitch, 0.0f, x * out));
        rot(bone::LowerArmL + o, euler(elbow, 0.0f, 0.0f));
        rot(bone::HandL + o, euler(0.1f, x * -0.15f, x * -0.1f));
    }
    // Puts leg `side`'s ankle at `ankle` (character space), the foot pitched toes-up by `pitch`.
    void leg(int side, glm::vec3 ankle, float pitch) {
        const int up = side == 0 ? bone::UpperLegL : bone::UpperLegR;
        const glm::quat hr = pose[bone::Hips].r;
        const glm::vec3 hip = pose[bone::Hips].t + hr * (j_[std::size_t(up)] - j_[bone::Hips]);
        const glm::vec3 t = glm::inverse(hr) * (ankle - hip);  // in the pelvis' frame
        const float l1 = thigh_, l2 = shin_;
        const float d = std::clamp(glm::length(t), 0.1f * (l1 + l2), 0.9995f * (l1 + l2));
        const glm::vec3 dir = glm::length(t) > 1e-5f ? glm::normalize(t) : -kY;
        const glm::vec3 pole(0.0f, 0.0f, -1.0f);  // knees forward
        glm::vec3 n = pole - dir * glm::dot(pole, dir);
        n = glm::length(n) > 1e-4f ? glm::normalize(n) : kY;
        const float a = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d);
        const glm::vec3 knee = dir * a + n * std::sqrt(std::max(l1 * l1 - a * a, 0.0f));
        const glm::vec3 u = glm::normalize(knee), w = glm::normalize(dir * d - knee);
        const glm::vec3 fwd = glm::normalize(n - u * glm::dot(n, u));
        const glm::vec3 y = -u, z = -fwd;
        const glm::quat q1 = glm::quat_cast(glm::mat3(glm::cross(y, z), y, z));
        const glm::quat q2 = glm::angleAxis(-std::acos(std::clamp(glm::dot(u, w), -1.0f, 1.0f)), kX);
        rot(up, q1);
        rot(up + 1, q2);
        rot(up + 2, glm::inverse(hr * q1 * q2) * glm::angleAxis(pitch, kX));
    }
    // Feet where they stand at rest, flat.
    void feet(float apart = 0.02f) {
        for (int side = 0; side < 2; ++side) {
            glm::vec3 a = j_[std::size_t(side == 0 ? bone::FootL : bone::FootR)];
            a.x += (side == 0 ? -1.0f : 1.0f) * apart * s_;
            leg(side, a, 0.0f);
        }
    }

private:
    std::array<glm::vec3, bone::Count> j_;
    float s_, thigh_ = 0.4f, shin_ = 0.4f;
};

Clip makeClip(const char* name, const std::vector<float>& times, const std::vector<Pose>& poses) {
    Clip c;
    c.name = name;
    c.duration = times.back();
    for (int b = bone::Hips; b < bone::Count; ++b) {
        Channel ch;
        ch.node = b;
        ch.path = Channel::Rotation;
        ch.times = times;
        for (const Pose& p : poses) {
            const glm::quat q = p[std::size_t(b)].r;
            ch.values.push_back({q.x, q.y, q.z, q.w});
        }
        c.channels.push_back(std::move(ch));
    }
    Channel t;
    t.node = bone::Hips;
    t.path = Channel::Translation;
    t.times = times;
    for (const Pose& p : poses) t.values.push_back(glm::vec4(p[bone::Hips].t, 0.0f));
    c.channels.push_back(std::move(t));
    return c;
}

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

Pose standing(const Rig& rig, const Build& b, float breath = 0.0f, float shift = 0.0f) {
    Poser p(rig, b);
    p.hips({shift * p.scale(), -0.01f * p.scale(), 0.0f}, euler(0.0f));
    p.torso(0.01f - 0.015f * breath, 0.0f);
    p.feet();
    p.arm(0, 0.03f, 0.07f, 0.12f);
    p.arm(1, 0.03f, 0.07f, 0.12f);
    return p.pose;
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
}

}  // namespace anim
