#pragma once
#include "tree_batch.hpp"
#include <algorithm>
#include <cmath>


class DrawDistance {
public:
    void reset(float maximum) { *this = DrawDistance{}; maximum_ = maximum; }

    bool sample(float seconds) {
        if (!std::isfinite(seconds) || seconds <= 0.0f) return false;
        seconds = std::min(seconds, .25f);
        average_ += (seconds - average_) * (1.0f - std::exp(-seconds / .65f));
        elapsed_ += seconds;
        if (average_ > .020f) {
            slow_ += seconds;
            fast_ = 0.0f;
        } else if (average_ < .0175f) {
            fast_ += seconds;
            slow_ = 0.0f;
        } else {
            slow_ = fast_ = 0.0f;
        }
        if (elapsed_ < 2.0f) return false;
        float next = quality_;
        if (slow_ >= .65f) next = std::max(std::min(1.0f, .3f / maximum_), quality_ * .7f);
        else if (fast_ >= 4.0f) next = std::min(1.0f, quality_ / .7f);
        if (next == quality_) return false;
        quality_ = next;
        elapsed_ = slow_ = fast_ = 0.0f;
        return true;
    }

    float scale() const { return maximum_ * quality_; }

private:
    float maximum_ = 1.0f, quality_ = 1.0f, average_ = .020f;
    float elapsed_ = 0.0f, slow_ = 0.0f, fast_ = 0.0f;
};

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
    float meshRadius(float vegetationScale, float aboveGround) const {
        const float ground=std::max(tree_batch::kClose.end,(nearDistance()-16.f)*vegetationScale);
        const float aerial=50.f+50.f*std::clamp((scale_-.6f)/.4f,0.f,1.f);
        return std::lerp(ground,aerial,glm::smoothstep(4.f,18.f,aboveGround));
    }
    float farDistance() const { return gen::kTreeFar * scale_; }
private:
    float average_ = 10, scale_ = 1;
};

// Driver timestamps can interrupt tile rendering. On devices where that
// is costly, vary the spacing so updates at 30 and 8 Hz get sampled too.
// Captures start with timing enabled and never reuse a stale measurement.
class GpuSamples {
public:
    bool sparseDevice=false;

    bool record() {
        if (!adaptive_ || !sparseDevice) return true;
        constexpr int interval[]{4,5,6,4};
        if (wait_) {
            --wait_;
            return false;
        }
        wait_=interval[next_]-1;
        next_=(next_+1)%4;
        return true;
    }

    float budget(float measured) {
        adaptive_=true;
        if (!sparseDevice) return measured;
        if (measured>0.f && std::isfinite(measured)) last_=measured;
        return last_;
    }
private:
    bool adaptive_=false;
    int wait_=0,next_=0;
    float last_=0.f;
};
