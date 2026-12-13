#pragma once
#include "gen/plants.hpp"
#include <algorithm>
#include <cmath>

// Smoothed work time excludes presentation waits. Slow recovery avoids threshold hunting.
class TreeDetail {
public:
    void sample(float milliseconds, float seconds) {
        if (!std::isfinite(milliseconds) || !std::isfinite(seconds) ||
            milliseconds <= 0 || milliseconds > 250 || seconds <= 0 || seconds > .25f) return;
        average_ += (milliseconds - average_) * (1 - std::exp(-seconds / 1.5f));
        float target = scale_;
        if (average_ > 11) target = std::clamp(std::sqrt(10.f / average_), .35f, 1.f);
        else if (average_ < 8.5f) target = 1;
        const float rate = target < scale_ ? .12f : .025f;
        scale_ += std::clamp(target - scale_, -rate * seconds, rate * seconds);
    }
    float nearDistance() const { return gen::kTreeNear * std::max(.5f, scale_); }
    float farDistance() const { return gen::kTreeFar * scale_; }
private:
    float average_ = 10, scale_ = 1;
};
