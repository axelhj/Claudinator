#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

class ResolutionScale {
public:
    // The display can hold a finished frame until the next refresh. When
    // timestamps are available, avoid charging that idle time to the scene.
    void sample(float seconds, float workMs = 0.0f) {
        if (!std::isfinite(seconds) || seconds <= 0 || seconds > .25f) return;
        const float frameMs = seconds * 1000.f;
        const float cost = workMs > 0 ? std::min(workMs, frameMs) : frameMs;
        const float dt = std::min(seconds, .05f);
        // Filter short spikes, then ease the rate itself towards zero around
        // 100 FPS. Sustained spare time restores pixels more slowly.
        averageMs_ += (std::min(cost, 25.f) - averageMs_) * (1.f - std::exp(-dt / .18f));
        const float pressure = std::clamp((averageMs_ - 10.2f) / 6.f, 0.f, 1.f);
        const float headroom = std::clamp((9.8f - averageMs_) / 2.f, 0.f, 1.f);
        const float target = -.055f * pressure + .035f * headroom;
        rate_ += (target - rate_) * (1.f - std::exp(-dt / .22f));
        fraction_ = std::clamp(fraction_ + dt * rate_, .7f, 1.f);
        if (fraction_ == .7f || fraction_ == 1.f) rate_ = 0.f;
    }

    float pixelFraction() const { return fraction_; }

    std::uint32_t dimension(std::uint32_t native) const {
        // A 30% cut in pixel count scales both axes by sqrt(.70).
        // Round up so even odd-sized windows keep at least 70% of the pixels.
        return std::uint32_t(std::ceil(native * std::sqrt(std::max(.70, double(fraction_)))));
    }

private:
    float averageMs_ = 10.f, rate_ = 0.f, fraction_ = 1.f;
};
