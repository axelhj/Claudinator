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
        if (average_ > 11.f) scale_ = std::max(.6f, scale_ - .12f * seconds);
        else if (average_ < 8.5f) scale_ = std::min(1.f, scale_ + .025f * seconds);
    }
    float nearDistance() const { return gen::kTreeNear * scale_; }
    float farDistance() const { return gen::kTreeFar * scale_; }
private:
    float average_ = 10, scale_ = 1;
};
