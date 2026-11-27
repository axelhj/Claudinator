#include "traffic/driver.hpp"

#include <algorithm>
#include <cmath>

namespace traffic {

Driver::Driver(const Lanes& lanes, int lane, double s, float wheelbase, std::uint64_t seed)
    : lanes_(&lanes), lane_(lane), s_(s), wheelbase_(wheelbase), rng_(seed) {}

int Driver::following(std::size_t k) {
    while (next_.size() <= k) {
        const int from = next_.empty() ? lane_ : next_.back();
        const std::vector<int>& options = lanes_->lanes[std::size_t(from)].next;
        if (options.empty()) return -1;
        // Prefer not to turn round when there is another way.
        int pick = options[rng_.below(std::uint32_t(options.size()))];
        for (int tries = 0; tries < 3 && options.size() > 1; ++tries) {
            const Lane& l = lanes_->lanes[std::size_t(pick)];
            if (!(l.link && l.speed <= 3.0f)) break;
            pick = options[rng_.below(std::uint32_t(options.size()))];
        }
        next_.push_back(pick);
    }
    return next_[k];
}

void Driver::track(glm::dvec2 pos) {
    // Nearest point on this lane round the last place (cars only go forward along it).
    for (int hop = 0; hop < 3; ++hop) {
        const Lane& l = lanes_->lanes[std::size_t(lane_)];
        double best = 1e18, bestS = s_;
        const double hi = std::min(l.length(), s_ + 20.0);
        for (double s = std::max(0.0, s_ - 2.0);; s = std::min(s + 0.5, hi)) {
            const double d = glm::length(l.point(s) - pos);
            if (d < best) best = d, bestS = s;
            if (s >= hi) break;
        }
        s_ = std::max(s_, bestS);
        if (s_ < l.length() - 0.3) return;
        const int n = following(0);
        if (n < 0) return;
        next_.pop_front();
        lane_ = n;
        s_ = 0.0;
    }
}

glm::dvec2 Driver::ahead(double d) {
    int lane = lane_;
    double s = s_ + d;
    for (std::size_t k = 0; s > lanes_->lanes[std::size_t(lane)].length(); ++k) {
        const int n = following(k);
        if (n < 0) break;
        s -= lanes_->lanes[std::size_t(lane)].length();
        lane = n;
    }
    return lanes_->lanes[std::size_t(lane)].point(s);
}

int Driver::nextJunction() const {
    const Lane& l = lanes_->lanes[std::size_t(lane_)];
    if (l.link) return lanes_->nodes[std::size_t(l.node)].degree > 2 ? l.node : -1;
    return lanes_->nodes[std::size_t(l.node)].degree > 2 ? l.node : -1;
}

double Driver::toLaneEnd() const { return lanes_->lanes[std::size_t(lane_)].length() - s_; }

// The fastest speed now that can still slow to every lane's limit and bend ahead in time.
float Driver::plannedSpeed() {
    float v = lanes_->lanes[std::size_t(lane_)].speed;
    double d = toLaneEnd();
    for (std::size_t k = 0; k < 4 && d < 60.0; ++k) {
        const int n = following(k);
        if (n < 0) break;
        v = std::min(v, float(std::sqrt(double(lanes_->lanes[std::size_t(n)].speed) * lanes_->lanes[std::size_t(n)].speed + 2.0 * kBrake * d)));
        d += lanes_->lanes[std::size_t(n)].length();
    }
    // Bends: the turn over 8 m at points ahead.
    for (double a = 4.0; a <= 40.0; a += 6.0) {
        const glm::dvec2 p0 = ahead(a - 4.0), p1 = ahead(a), p2 = ahead(a + 4.0);
        const glm::dvec2 u = p1 - p0, w = p2 - p1;
        if (glm::length(u) < 1e-3 || glm::length(w) < 1e-3) continue;
        const double turn = std::acos(std::clamp(glm::dot(glm::normalize(u), glm::normalize(w)), -1.0, 1.0));
        const double curvature = turn / 4.0;
        if (curvature < 1e-3) continue;
        const double bend = std::sqrt(kLateralAccel / curvature);
        v = std::min(v, float(std::sqrt(bend * bend + 2.0 * kBrake * std::max(a - 4.0, 0.0))));
    }
    return v;
}

phys::DriveInput Driver::update(const Sense& in, float dt) {
    timer_ += dt;
    const glm::dvec2 pos(in.pos);
    phys::DriveInput out;
    const float drop = lastSpeed_ - in.speed;
    lastSpeed_ = in.speed;

    if (state_ == DriverState::Crashed) {
        out.handbrake = true;
        if (timer_ > kCrashTime && in.upright) {
            const glm::dvec2 to = ahead(6.0) - pos;
            awaySteer_ = float(in.forward.y * to.x - in.forward.x * to.y) > 0.0f ? 1.0f : -1.0f;
            enter(DriverState::Recover);
        }
        return out;
    }
    if (state_ == DriverState::Recover) {  // reverse, front swinging toward the route
        out.throttle = -0.6f;
        out.steer = awaySteer_;
        if (timer_ > kRecoverTime) enter(DriverState::Rejoin);
        return out;
    }
    if (state_ == DriverState::Rejoin) {
        double s = 0.0;
        const int l = lanes_->nearest(pos, glm::dvec2(in.forward), 15.0, s);
        if (l < 0) {
            enter(DriverState::Crashed);
            timer_ = -1e9f;  // for good: the traffic removes it out of sight
            return out;
        }
        lane_ = l, s_ = s, next_.clear(), stuck_ = 0.0f;
        enter(DriverState::Cruise);
    }

    track(pos);
    const glm::dvec2 onRoute = lanes_->lanes[std::size_t(lane_)].point(s_);
    if (!in.upright || glm::length(onRoute - pos) > 4.0 || (drop > 4.0f && in.speed < 3.0f)) {
        enter(DriverState::Crashed);
        out.handbrake = true;
        return out;
    }

    // Speed: the plan, the car ahead, a held junction.
    float v = plannedSpeed();
    DriverState next = DriverState::Cruise;
    const float follow = in.gap < 1e8f ? std::max(0.0f, std::min(in.gapSpeed + (in.gap - 5.0f) * 0.5f, (in.gap - 3.0f) / 2.0f + in.gapSpeed)) : 1e9f;
    if (follow < v) v = follow, next = DriverState::Follow;
    if (in.junctionHeld && !lanes_->lanes[std::size_t(lane_)].link) {
        const float stop = float(std::sqrt(2.0 * kBrake * std::max(toLaneEnd() - 1.5, 0.0)));
        if (stop < v) v = stop, next = DriverState::Yield;
    }
    target_ = v;
    if (next != state_) enter(next);

    stuck_ = v > 3.0f && in.speed < 0.5f ? stuck_ + dt : 0.0f;
    if (stuck_ > kStuckTime) {
        enter(DriverState::Crashed);
        timer_ = kCrashTime;  // straight to backing up
        return out;
    }

    // Pure pursuit.
    const double look = std::clamp(4.0 + in.speed * 0.6, 5.0, 18.0);
    const glm::dvec2 to = ahead(look) - pos;
    const float angle = float(std::atan2(in.forward.y * to.x - in.forward.x * to.y,
                                         in.forward.x * to.x + in.forward.y * to.y));  // + = left
    const float delta = std::atan(2.0f * wheelbase_ * std::sin(angle) / float(look));
    const float limit = 1.0f / (1.0f + std::abs(in.speed) * 0.06f);  // = Vehicle::drive
    out.steer = std::clamp(-delta / (phys::Vehicle::kMaxSteer * limit), -1.0f, 1.0f);

    const float err = v - in.speed;
    if (v < 0.3f && in.speed < 0.8f) out.handbrake = true;
    else out.throttle = std::clamp(err * 0.4f, -1.0f, 1.0f);
    return out;
}

}  // namespace traffic
