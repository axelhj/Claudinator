#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

namespace phys {

inline constexpr float kSteeringCommit = .125f;
inline constexpr double kFullSteeringDelay = .40;
inline constexpr double kSteeringRecovery = .70;
inline constexpr double kSteeringOpening = .50;

struct SteeringAuthority {
    int direction = 0;
    double hold = 0, recoveryHold = 0, recovery = 0, opening = 0;
    float openingFrom = 1.0f;
    float limit = 1.0f;
    bool unlocked = false;
};

inline SteeringAuthority steeringAuthority(SteeringAuthority state, float input, bool braking,
                                           float ordinaryLimit, double dt) {
    constexpr double timeTolerance = 1e-6;
    const int direction = std::abs(input) >= .99f ? (input > 0.0f ? 1 : -1) : 0;
    state.hold = direction == 0 ? 0.0
        : std::min(kFullSteeringDelay + kSteeringOpening, (direction == state.direction ? state.hold : 0.0) + dt);
    state.direction = direction;
    state.recoveryHold = direction == 0 ? 0.0 : std::min(double(kSteeringCommit), state.recoveryHold + dt);

    if (braking && input != 0.0f) {
        state.unlocked = true;
        state.opening = kSteeringOpening;
        state.recovery = 0.0;
    } else if (state.unlocked) {
        state.recovery = state.recoveryHold >= kSteeringCommit ? 0.0 : state.recovery + dt;
        state.unlocked = state.recovery + timeTolerance < kSteeringRecovery;
        state.opening = std::min(state.opening + dt, kSteeringOpening);
    } else if (state.hold > kFullSteeringDelay + timeTolerance) {
        state.unlocked = true;
        state.openingFrom = ordinaryLimit;
        state.opening = state.hold - kFullSteeringDelay;
        state.recovery = 0.0;
    }

    const float t = float(std::clamp(state.opening / kSteeringOpening, 0.0, 1.0));
    const float ease = t * t * (3.0f - 2.0f * t);
    state.limit = state.unlocked ? std::lerp(state.openingFrom, 1.0f, ease) : ordinaryLimit;
    return state;
}

struct SteeringGrip {
    std::optional<float> rollingAngle;
    double duration = 0;
    int trend = 0;
};

inline SteeringGrip estimateSteeringGrip(SteeringGrip state, std::optional<float> measured, double dt) {
    constexpr double window = .030;
    if (!measured || (state.rollingAngle && std::abs(*measured - *state.rollingAngle) < .001f)) {
        state.trend = 0;
        state.duration = 0;
        return state;
    }

    const float delta = *measured - state.rollingAngle.value_or(0.0f);
    const int trend = !state.rollingAngle || delta >= 0.0f ? 1 : -1;
    state.duration = std::min(window, (trend == state.trend ? state.duration : 0.0) + dt);
    state.trend = trend;
    if (state.duration >= window) {
        if (state.rollingAngle) {
            const float blend = float(-std::expm1(-dt / window));
            state.rollingAngle = std::lerp(*state.rollingAngle, *measured, blend);
        } else {
            state = {*measured};
        }
    }
    return state;
}

inline float steeringGripLimit(const SteeringGrip& grip, float input, float maxAngle, float precision) {
    if (!grip.rollingAngle) return 1.0f;
    // The lateral tire curve peaks at 5 degrees of slip. Leave margin before the peak.
    constexpr float slipAllowance = .07853982f;  // 4.5 degrees in radians
    const float inTurn = *grip.rollingAngle * (input < 0.0f ? -1.0f : 1.0f);
    return std::clamp((inTurn + slipAllowance) / maxAngle, precision, 1.0f);
}

} // namespace phys
