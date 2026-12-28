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
        // Adaptive tree detail and general draw distance can both contract.
        // Never let their product overtake the walking layers. Low flight
        // trades a 100 m radius for 50 m under sustained frame pressure.
        const float ground=std::max(tree_batch::kClose.end,(nearDistance()-16.f)*vegetationScale);
        const float aerial=50.f+50.f*std::clamp((scale_-.6f)/.4f,0.f,1.f);
        return std::lerp(ground,aerial,glm::smoothstep(4.f,18.f,aboveGround));
    }
    float farDistance() const { return gen::kTreeFar * scale_; }
private:
    float average_ = 10, scale_ = 1;
};
