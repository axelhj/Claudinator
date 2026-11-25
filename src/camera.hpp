// Fly / walk camera. Pure maths, no GL or SDL, so it is unit-tested.
// Conventions: +Y up, yaw 0 looks along -Z, positive yaw turns right (toward +X).
#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

// Flat ground until terrain (stage 6). Moves to grid.hpp in step 2a.
inline float groundHeight(float /*x*/, float /*z*/) { return 0.0f; }

struct CameraInput {
    glm::vec3 move{0.0f};  // x right, y up, z forward; each in [-1, 1]
    glm::vec2 look{0.0f};  // mouse delta in pixels (x right, y down)
    bool fast = false;
};

struct Camera {
    static constexpr float kEyeHeight = 1.7f;  // metres above ground in walk mode
    static constexpr float kWalkSpeed = 5.0f;  // m/s, x2 when fast
    static constexpr float kFlySpeed = 50.0f;  // m/s, x6 when fast, x speedScale (mouse wheel)
    static constexpr float kMouseSensitivity = 0.0025f;  // radians per pixel
    static constexpr float kMaxPitch = 1.55f;

    glm::vec3 pos{0.0f, kEyeHeight, 0.0f};
    float yaw = 0.0f;    // radians
    float pitch = 0.0f;  // radians, + looks up
    float fovY = glm::radians(60.0f);
    bool walk = false;
    float speedScale = 1.0f;  // fly speed multiplier

    // Mouse-wheel notches scale fly speed by 1.25 each, kept within [1/20, 50].
    void scaleSpeed(float notches) {
        speedScale = std::clamp(speedScale * std::pow(1.25f, notches), 0.05f, 50.0f);
    }

    glm::vec3 forward() const {
        return {std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                -std::cos(pitch) * std::cos(yaw)};
    }
    glm::vec3 right() const { return {std::cos(yaw), 0.0f, std::sin(yaw)}; }

    void lookAt(glm::vec3 target) {
        const glm::vec3 d = glm::normalize(target - pos);
        pitch = std::asin(std::clamp(d.y, -1.0f, 1.0f));
        yaw = std::atan2(d.x, -d.z);
    }

    glm::mat4 view() const { return glm::lookAt(pos, pos + forward(), {0.0f, 1.0f, 0.0f}); }
    glm::mat4 proj(float aspect) const { return glm::perspective(fovY, aspect, 0.1f, 5000.0f); }

    void update(const CameraInput& in, float dt) {
        yaw += in.look.x * kMouseSensitivity;
        pitch = std::clamp(pitch - in.look.y * kMouseSensitivity, -kMaxPitch, kMaxPitch);

        glm::vec3 v;
        float speed;
        if (walk) {
            const glm::vec3 flatForward{std::sin(yaw), 0.0f, -std::cos(yaw)};
            v = flatForward * in.move.z + right() * in.move.x;
            speed = kWalkSpeed * (in.fast ? 2.0f : 1.0f);
        } else {
            v = forward() * in.move.z + right() * in.move.x + glm::vec3(0, in.move.y, 0);
            speed = kFlySpeed * speedScale * (in.fast ? 6.0f : 1.0f);
        }
        const float len = glm::length(v);
        if (len > 1.0f) v /= len;  // diagonals are not faster
        pos += v * speed * dt;
        if (walk) pos.y = groundHeight(pos.x, pos.z) + kEyeHeight;
    }
};
