// The vehicle cameras (pure maths, unit-tested), keys 5-8 (7 is the vehicle's own chase camera),
// the same for cars, aircraft and trains (on foot, 6 is first person and the rest third):
// - Roadside: a point beside the road ahead, the camera turning to watch the car go by; once
//   the car is past and 35 m on (or 80 m off), a new point ahead. Kept clear by a cast.
// - FirstPerson: the driver's eyes (`eye` in the model, else left of the middle by a car's
//   roof), looking along the vehicle; the mouse looks round, easing back ahead a second after
//   it rests.
// - Side: an action camera fixed beside the car's left flank, looking along it.
// Yaw / pitch follow Camera's convention (yaw 0 looks along -z, + pitch looks up).
#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>

struct CarCamera {
    enum class View { Roadside, FirstPerson, Behind, Side };
    static constexpr float kAhead = 14.0f, kAheadPerSpeed = 1.6f;  // m (+ m per m/s) a roadside point leads
    static constexpr float kAside = 7.0f, kHeight = 1.4f;          // m off the car's way, up
    static constexpr float kPast = 35.0f, kLost = 80.0f;           // m: time for a new point
    static constexpr float kSensitivity = 0.0025f, kMaxLookYaw = 2.2f, kMaxLookPitch = 0.8f;
    static constexpr float kLookBack = 2.0f;  // 1/s easing back ahead once the mouse rests a second

    // Free distance from `from` along unit `dir` up to maxDist.
    using Cast = std::function<float(glm::vec3 from, glm::vec3 dir, float maxDist)>;

    View view = View::Behind;
    glm::vec3 pos{0.0f};
    float yaw = 0.0f, pitch = 0.0f;
    std::optional<glm::vec3> roadside;  // the current point
    float lookYaw = 0.0f, lookPitch = 0.0f, sinceLook = 0.0f;

    void select(View v) {
        view = v;
        roadside.reset();
        lookYaw = lookPitch = sinceLook = 0.0f;
    }

    // body: the vehicle's model -> world (+x the driver's side, on the left; +y up; +z ahead);
    // half: its half extents; velocity in m/s; eye: the driver's eye in the model (first
    // person). Behind leaves pos / yaw / pitch alone.
    void update(const glm::mat4& body, glm::vec3 half, glm::vec3 velocity, glm::vec2 look, float dt, const Cast& cast,
                std::optional<glm::vec3> eye = std::nullopt) {
        const glm::vec3 at(body[3]), right(body[0]), up(body[1]), ahead(body[2]);
        switch (view) {
            case View::Behind: return;
            case View::FirstPerson: {
                if (look != glm::vec2(0.0f)) {
                    lookYaw = std::clamp(lookYaw + look.x * kSensitivity, -kMaxLookYaw, kMaxLookYaw);
                    lookPitch = std::clamp(lookPitch - look.y * kSensitivity, -kMaxLookPitch, kMaxLookPitch);
                    sinceLook = 0.0f;
                } else if ((sinceLook += dt) > 1.0f) {
                    const float k = std::exp(-kLookBack * dt);
                    lookYaw *= k, lookPitch *= k;
                }
                pos = eye ? glm::vec3(body * glm::vec4(*eye, 1.0f))
                          : at + right * (half.x * 0.35f) + up * (half.y * 1.5f) + ahead * (half.z * 0.05f);
                // Mouse right turns the view right: toward -x in the body frame (+x is Jolt's left).
                const glm::vec3 flat = ahead * std::cos(lookYaw) - right * std::sin(lookYaw);
                aim(flat * std::cos(lookPitch) + up * std::sin(lookPitch));
                return;
            }
            case View::Side:
                pos = at + right * (half.x + 1.4f) + up * (half.y * 1.1f) - ahead * (half.z * 0.4f);
                aim(ahead - right * 0.1f - up * 0.06f);
                return;
            case View::Roadside: {
                const bool past = roadside && glm::dot(at - *roadside, roadsideHeading_) > kPast;
                if (!roadside || past || glm::distance(*roadside, at) > kLost) {
                    glm::vec3 way(velocity.x, 0.0f, velocity.z);
                    const float speed = glm::length(way);
                    const glm::vec3 vertical(0.0f, 1.0f, 0.0f);
                    if (speed <= 2.0f) {
                        way = glm::vec3(ahead.x, 0.0f, ahead.z);
                        if (glm::dot(way, way) < 0.01f) way = glm::cross(right, vertical);
                    }
                    way = glm::normalize(way);
                    roadsideHeading_ = way;
                    const glm::vec3 side = glm::cross(way, vertical);
                    const glm::vec3 from = at + glm::vec3(0.0f, kHeight, 0.0f);
                    const glm::vec3 want = from + way * (kAhead + kAheadPerSpeed * speed) + side * kAside;
                    const float len = glm::length(want - from);
                    const glm::vec3 dir = (want - from) / len;
                    const float free = cast ? cast(from, dir, len) : len;
                    roadside = from + dir * std::max(free - 0.3f, 1.0f);
                }
                pos = *roadside;
                aim(at + up * 0.8f - pos);
                return;
            }
        }
    }

private:
    glm::vec3 roadsideHeading_{0.0f};

    void aim(glm::vec3 dir) {
        if (glm::dot(dir, dir) < 1e-8f) return;
        dir = glm::normalize(dir);
        yaw = std::atan2(dir.x, -dir.z);
        pitch = std::asin(std::clamp(dir.y, -1.0f, 1.0f));
    }
};
