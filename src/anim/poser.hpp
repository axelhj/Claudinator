// Authoring poses and clips on humanRig (anim/human.hpp), shared by the clip files
// (human_clips.cpp, human_seated.cpp): internal to them.
#pragma once

#include "anim/human.hpp"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace anim::posing {

inline constexpr float kPi = std::numbers::pi_v<float>;
inline const glm::vec3 kX(1, 0, 0), kY(0, 1, 0), kZ(0, 0, 1);

inline float smooth(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

inline glm::quat euler(float pitch, float yaw = 0.0f, float roll = 0.0f) {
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

inline Clip makeClip(const char* name, const std::vector<float>& times, const std::vector<Pose>& poses) {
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

inline Pose standing(const Rig& rig, const Build& b, float breath = 0.0f, float shift = 0.0f) {
    Poser p(rig, b);
    p.hips({shift * p.scale(), -0.01f * p.scale(), 0.0f}, euler(0.0f));
    p.torso(0.01f - 0.015f * breath, 0.0f);
    p.feet();
    p.arm(0, 0.03f, 0.07f, 0.12f);
    p.arm(1, 0.03f, 0.07f, 0.12f);
    return p.pose;
}

}  // namespace anim::posing
