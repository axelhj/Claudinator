// Third-person camera (pure maths, unit-tested). It follows loosely, never fixed to the player:
// the mouse orbits it; its focus springs toward a point above and a little ahead of the player;
// while the player moves and the mouse rests it swings behind the direction of travel; after
// the player stands still a while it re-centres gently behind them. A sphere cast keeps it
// out of walls: it pulls in at once and eases back out slowly. Aiming moves it in over the
// right shoulder (and stops the swings: the mouse aims).
// Yaw / pitch follow Camera's convention (yaw 0 looks along -z, + pitch looks up).
#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>

struct FollowCamera {
    static constexpr float kDistance = 4.5f;      // m behind the focus
    static constexpr float kFocusHeight = 1.6f;   // m above the feet
    static constexpr float kLead = 0.35f;         // s of horizontal velocity the focus leads by
    static constexpr float kMaxLead = 2.0f;       // m, at most
    static constexpr float kFocusRate = 5.0f;     // 1/s spring toward the focus target
    static constexpr float kPitch = -0.22f;       // rest pitch (looking a little down)
    static constexpr float kMinPitch = -1.2f, kMaxPitch = 0.7f;
    static constexpr float kSwingDelay = 0.8f;    // s after the last mouse move
    static constexpr float kSwingRate = 1.6f;     // 1/s at run speed
    static constexpr float kIdleDelay = 3.0f;     // s standing still before re-centring
    static constexpr float kRecentreRate = 0.8f;  // 1/s
    static constexpr float kPullOutRate = 1.2f;   // 1/s back out after a wall
    static constexpr float kRadius = 0.25f;       // collision sphere
    static constexpr float kSensitivity = 0.0025f;  // rad per mouse pixel
    static constexpr float kAimDistance = 2.4f, kAimShoulder = 1.0f, kAimRate = 10.0f;

    // Free distance from `from` along unit `dir` up to maxDist (a sphere cast of kRadius).
    using Cast = std::function<float(glm::vec3 from, glm::vec3 dir, float maxDist)>;

    float yaw = 0.0f, pitch = kPitch;
    float range = kDistance, height = kFocusHeight;  // on foot; a car sets its own
    float distance = kDistance;  // current, after collision
    glm::vec3 focus{0.0f};
    float sinceLook = 1e3f, still = 0.0f;  // seconds
    bool placed = false;
    bool aiming = false;  // set before update()
    bool manual = false;  // first person: the mouse alone turns it (no swing behind, no re-centring)
    float maxPitch = kMaxPitch;  // a car lowers it (the camera stays over the roof)
    float aim = 0.0f;     // 0..1 toward the shoulder view

    glm::vec3 forward() const {
        return {std::cos(pitch) * std::sin(yaw), std::sin(pitch), -std::cos(pitch) * std::cos(yaw)};
    }
    glm::vec3 eye() const { return focus - forward() * distance; }

    static float wrap(float a) {
        constexpr float pi = std::numbers::pi_v<float>;
        return a - 2.0f * pi * std::floor((a + pi) / (2.0f * pi));
    }
    static float ease(float rate, float dt) { return 1.0f - std::exp(-rate * dt); }

    // Puts the camera behind a player facing `facingYaw` at once (spawn, mode switch).
    void snap(glm::vec3 feet, float facingYaw) {
        yaw = facingYaw;
        pitch = kPitch;
        focus = feet + glm::vec3(0.0f, height, 0.0f);
        distance = range;
        placed = true;
    }

    // look = mouse pixels this frame (x right, y down); velocity of the player in m/s.
    void update(glm::vec3 feet, glm::vec3 velocity, float facingYaw, glm::vec2 look, float dt,
                const Cast& cast) {
        if (!placed) snap(feet, facingYaw);
        if (look != glm::vec2(0.0f)) {
            yaw = wrap(yaw + look.x * kSensitivity);
            pitch = std::clamp(pitch - look.y * kSensitivity, kMinPitch, maxPitch);
            sinceLook = 0.0f;
        } else {
            sinceLook += dt;
        }
        const glm::vec3 flat(velocity.x, 0.0f, velocity.z);
        const float speed = glm::length(flat);
        still = speed < 0.3f ? still + dt : 0.0f;

        aim += ((aiming ? 1.0f : 0.0f) - aim) * ease(kAimRate, dt);
        const bool settle = !aiming && !manual && sinceLook > kSwingDelay;  // aiming: the mouse decides
        if (settle && speed > 1.0f) {
            // Swing behind the travel direction, not when running at the camera (no flip).
            const float d = wrap(std::atan2(flat.x, -flat.z) - yaw);
            const float weight = 1.0f - std::clamp((std::abs(d) - 1.8f) / 0.6f, 0.0f, 1.0f);
            const float rate = kSwingRate * std::min(speed / 5.0f, 1.5f) * weight;
            yaw = wrap(yaw + d * ease(rate, dt));
            pitch += (kPitch - pitch) * ease(rate * 0.5f, dt);
        } else if (settle && still > kIdleDelay) {
            yaw = wrap(yaw + wrap(facingYaw - yaw) * ease(kRecentreRate, dt));
            pitch += (kPitch - pitch) * ease(kRecentreRate, dt);
        }

        pitch = std::min(pitch, maxPitch);
        const glm::vec3 right(std::cos(yaw), 0.0f, std::sin(yaw));
        // The focus moves with the player, then springs toward the target: no lag that grows
        // with speed, and the lead is capped (at car speeds it put the camera ahead of the car).
        glm::vec3 lead = flat * kLead;
        if (glm::length(lead) > kMaxLead) lead *= kMaxLead / glm::length(lead);
        const glm::vec3 target = feet + glm::vec3(0.0f, height, 0.0f) + lead + right * (kAimShoulder * aim);
        focus += velocity * dt;
        focus += (target - focus) * ease(kFocusRate + 10.0f * aim, dt);

        const float reach = range + (kAimDistance - range) * aim;
        const float free = cast ? cast(focus, -forward(), reach) : reach;
        if (free < distance) distance = free;  // pull in at once
        else distance += (free - distance) * ease(kPullOutRate, dt);
        distance = std::max(distance, 0.4f);
    }
};
