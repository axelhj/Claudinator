// The time of day (pure, tested): kDay seconds of day, then kNight of night, fading over kFade
// at dusk (the night's start) and dawn (its end). The night is a simple dim: sun, sky, sea and
// clouds are scaled to kNightLight of the day's and turned blue (shaders/daylight.glsl), and
// lamps and lit windows glow. The sun itself stays put.
#pragma once

#include <algorithm>
#include <cmath>

namespace dayclock {

inline constexpr double kDay = 420.0, kNight = 120.0, kFade = 25.0;  // s
inline constexpr double kCycle = kDay + kNight;

inline double morning(double seconds) {
    return (std::floor(seconds / kCycle) + 1.0) * kCycle;
}

inline bool isNight(double seconds) {
    return seconds - (morning(seconds) - kCycle) >= kDay;
}

inline double advance(double seconds, double dt) {
    constexpr double kNightRate = 0.20;
    while (dt > 0.0) {
        const double nextMorning = morning(seconds);
        const bool night = isNight(seconds);
        const double boundary = night ? nextMorning : nextMorning - kNight;
        const double rate = night ? kNightRate : 1.0;
        const double untilBoundary = (boundary - seconds) / rate;
        if (dt < untilBoundary) return seconds + dt * rate;
        seconds = boundary;
        dt -= untilBoundary;
    }
    return seconds;
}
inline constexpr float kNightLight = 0.08f;  // the light at night, of the day's

struct Light {
    float light = 1.0f;  // scale on the sun's and sky's light
    float night = 0.0f;  // 0 by day .. 1 at night: how blue
    float glow = 0.0f;   // lamps and lit windows: 0 by day .. 1 at night (on a little early)
};

// The light `seconds` after the start of a day (wraps round).
inline Light at(double seconds) {
    const double u = seconds - kCycle * std::floor(seconds / kCycle);
    const auto smooth = [](double x) {
        x = std::clamp(x, 0.0, 1.0);
        return x * x * (3.0 - 2.0 * x);
    };
    const double dusk = smooth((u - kDay) / kFade), dawn = smooth((u - (kCycle - kFade)) / kFade);
    Light l;
    l.night = float(dusk * (1.0 - dawn));
    l.light = 1.0f + (kNightLight - 1.0f) * l.night;
    l.glow = std::min(l.night * 1.6f, 1.0f);
    return l;
}

}  // namespace dayclock
