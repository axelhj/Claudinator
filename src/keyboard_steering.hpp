#pragma once

#include "steering_authority.hpp"

#include <algorithm>
#include <cmath>

namespace phys {

inline float tapSteering(float speed, float wheelbase, float maxAngle) {
    const float v = std::abs(speed);
    const float t = std::clamp((v - 15.0f) / (100.0f / 3.6f - 15.0f), 0.0f, 1.0f);
    const float distance = 10.0f + 20.0f * t * t * (3.0f - 2.0f * t);
    // Aim a 67 ms reference gesture at a decimetre correction, then calibrate in physics.
    const float yawRate = 0.1f / (distance * 0.067f);
    return std::min(std::atan(wheelbase * yawRate / std::max(v, 5.0f)) / maxAngle, 0.15f);
}

class KeyboardSteering {
  public:
    void reset() { held_ = side_ = 0.0f; }
    float update(float input, float speed, float wheelbase, float maxAngle, float dt, float current, float limit = 1.0f) {
        input = std::clamp(input, -1.0f, 1.0f);
        dt = std::max(dt, 0.0f);
        const float side = input > 0.0f ? 1.0f : input < 0.0f ? -1.0f : 0.0f;
        // Preserve a committed gesture through countersteer; neutral rearms precision in 150 ms.
        constexpr float full = .3f, rearm = .15f;
        if (side == 0.0f)
            held_ = std::max(0.0f, held_ - (full - kSteeringCommit) * dt / rearm);
        else
            held_ = std::min(full, (side == side_ || held_ >= kSteeringCommit ? held_ : 0.0f) + dt);
        side_ = side;
        const float t = std::clamp((held_ - 0.1f) / 0.2f, 0.0f, 1.0f);
        const float precision = tapSteering(speed, wheelbase, maxAngle);
        const float target = input * std::min(limit, precision + (1.0f - precision) * t * t * (3.0f - 2.0f * t));
        const float change = (side == 0.0f ? 20.0f : 10.0f) * dt;
        return current + std::clamp(target - current, -change, change);
    }

  private:
    float held_ = 0.0f, side_ = 0.0f;
};

} // namespace phys
