#include "traffic/driver.hpp"

#include <algorithm>
#include <cmath>

namespace traffic {

Driver::Driver(const Lanes& lanes, int lane, double s, float wheelbase, std::uint64_t seed)
    : lanes_(&lanes), lane_(lane), s_(s), wheelbase_(wheelbase), rng_(seed) {}

void Driver::motorwayStyle(bool freight,unsigned style) {
    // Trucks and some unhurried drivers create natural speed differences.
    pace_=freight ? .72f : style%5==0 ? .82f : 1.f;
    mayPass_=pace_==1.f && style%3!=0;
}

void Driver::considerPass(std::span<const Obstacle> obstacles,int self,float dt) {
    if(!mayPass_) return;
    if(quarry_ || (state_!=DriverState::Cruise && state_!=DriverState::Follow)) {
        pass_.reset();
        return;
    }
    pass_.assess(lanes_->lanes[lane_],s_,obstacles,self,dt);
}

int Driver::following(std::size_t k) {
    while (next_.size() <= k) {
        const int from = next_.empty() ? lane_ : next_.back();
        const std::vector<int>& options = lanes_->lanes[std::size_t(from)].next;
        if (options.empty()) return -1;
        if (quarry_) {                                                                         
            int best = options[0];
            double bestD = 1e18;
            for (const int o : options) {
                const Lane& l = lanes_->lanes[std::size_t(o)];
                const double d = glm::length(l.pts.back() - *quarry_) + (l.link && l.speed <= 3.0f ? 40.0 : 0.0);
                if (d < bestD) bestD = d, best = o;
            }
            next_.push_back(best);
            continue;
        }
                                                              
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
        if(pass_.active()) pass_.reset();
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
    const auto& l=lanes_->lanes[std::size_t(lane)];
    return lane==lane_ ? pass_.point(l,s) : l.point(s);
}

int Driver::nextJunction() const {
    const Lane& l = lanes_->lanes[std::size_t(lane_)];
    if (l.link) return lanes_->nodes[std::size_t(l.node)].degree > 2 ? l.node : -1;
    return lanes_->nodes[std::size_t(l.node)].degree > 2 ? l.node : -1;
}

double Driver::toLaneEnd() const { return lanes_->lanes[std::size_t(lane_)].length() - s_; }

                                                                                          
float Driver::plannedSpeed() {
    float v = quarry_ ? kChaseSpeed : lanes_->lanes[std::size_t(lane_)].speed;
    if(!quarry_ && lanes_->lanes[lane_].motorway) {
        v*=pass_.active() ? 1.14f : pace_;
        // Wait for a safe opening if the outside lane is still occupied.
        if(pass_.active() && !pass_.returning() && toLaneEnd()<110.)
            v=std::min(v,float(std::sqrt(2.*kBrake*std::max(0.,toLaneEnd()-60.))));
    }
    const double lateral = quarry_ ? kChaseLateral : kLateralAccel;
    double d = toLaneEnd();
    for (std::size_t k = 0; k < 4 && d < 60.0 && !quarry_; ++k) {
        const int n = following(k);
        if (n < 0) break;
        v = std::min(v, float(std::sqrt(double(lanes_->lanes[std::size_t(n)].speed) * lanes_->lanes[std::size_t(n)].speed + 2.0 * kBrake * d)));
        d += lanes_->lanes[std::size_t(n)].length();
    }
                                                
    for (double a = 4.0; a <= 40.0; a += 6.0) {
        const glm::dvec2 p0 = ahead(a - 4.0), p1 = ahead(a), p2 = ahead(a + 4.0);
        const glm::dvec2 u = p1 - p0, w = p2 - p1;
        if (glm::length(u) < 1e-3 || glm::length(w) < 1e-3) continue;
        const double turn = std::acos(std::clamp(glm::dot(glm::normalize(u), glm::normalize(w)), -1.0, 1.0));
        const double curvature = turn / 4.0;
        if (curvature < 1e-3) continue;
        const double bend = std::sqrt(lateral / curvature);
        v = std::min(v, float(std::sqrt(bend * bend + 2.0 * kBrake * std::max(a - 4.0, 0.0))));
    }
    return v;
}

bool Driver::rejoin(glm::dvec2 pos, glm::vec2 forward) {
    double s = 0.0;
    const int l = lanes_->nearest(pos, glm::dvec2(forward), 15.0, s);
    if (l < 0) return false;
    lane_ = l, s_ = s, next_.clear(), stuck_ = 0.0f;
    return true;
}

phys::DriveInput Driver::steerAt(glm::dvec2 to, float look, const Sense& in, float v) const {
    phys::DriveInput out;
    const glm::dvec2 d = to - glm::dvec2(in.pos);
    const float angle = float(std::atan2(in.forward.y * d.x - in.forward.x * d.y,
                                         in.forward.x * d.x + in.forward.y * d.y));             
    float turn = std::sin(angle);
    if (pass_.active()) {
        // Damp the lateral swing as the car lines up with its new lane.
        const glm::vec2 dir(lanes_->lanes[lane_].dir(s_));
        turn -= .85f * glm::dot(in.forward, glm::vec2(dir.y, -dir.x));
    }
    const float delta = std::atan(2.0f * wheelbase_ * turn / look);
    // Invert the analogue rack the vehicle actually uses. At street speeds
    // a motorcycle has much less steering lock than a car at the same input.
    const float limit = in.bike ? phys::roadSteeringLimit(in.speed, wheelbase_)
                                : 1.0f / (1.0f + std::abs(in.speed) * 0.06f);
    out.steer = std::clamp(-delta / (phys::Vehicle::kMaxSteer * limit), -1.0f, 1.0f);
    const float err = v - in.speed;
    if (v < 0.3f && in.speed < 0.8f) out.handbrake = true;
    else out.throttle = std::clamp(err * 0.4f, -1.0f, 1.0f);
    return out;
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
            // The bike holds its service brake through zero while a brake
            // request persists. Release it before asking for reverse.
            if (in.bike) {
                if (in.speed > .06f) return out;
                out.handbrake = false;
            }
            enter(DriverState::Recover);
        }
        return out;
    }
    if (state_ == DriverState::Recover) {                                             
        out.throttle = -0.6f;
        out.steer = awaySteer_;
        if (timer_ > kRecoverTime) enter(DriverState::Rejoin);
        return out;
    }
                                                                                  
    if (quarry_) {
        next_.clear();                                      
        const glm::dvec2 to = *quarry_ - pos;
        if (glm::length(to) < kChaseDirect || state_ == DriverState::Chase) {
            if (glm::length(to) < kChaseDirect || !rejoin(pos, in.forward)) {
                if (state_ != DriverState::Chase) enter(DriverState::Chase);
                if (!in.upright) {
                    enter(DriverState::Crashed);
                    return out;
                }
                stuck_ = in.speed < 0.5f ? stuck_ + dt : 0.0f;
                if (stuck_ > kStuckTime) {
                    enter(DriverState::Crashed);
                    timer_ = kCrashTime;
                    return out;
                }
                const float off = std::abs(float(std::atan2(in.forward.y * to.x - in.forward.x * to.y,
                                                            in.forward.x * to.x + in.forward.y * to.y)));
                                                                                                
                const float close = std::max(float(glm::length(to)) - 4.0f, 0.0f) * 1.2f;
                return steerAt(*quarry_, std::max(float(glm::length(to)), 3.0f), in, std::min(kChaseSpeed * (1.0f - 0.7f * off / 3.1416f), close));
            }
            enter(DriverState::Cruise);
        }
    }
    if (state_ == DriverState::Rejoin) {
        if (!rejoin(pos, in.forward)) {
            if (quarry_) {                              
                enter(DriverState::Chase);
                return out;
            }
            enter(DriverState::Crashed);
            timer_ = -1e9f;                                                  
            return out;
        }
        enter(DriverState::Cruise);
    }

    track(pos);
    const glm::dvec2 onRoute = pass_.point(lanes_->lanes[lane_],s_);
    if (!in.upright || glm::length(onRoute - pos) > 4.0 || (drop > 4.0f && in.speed < 3.0f)) {
        enter(DriverState::Crashed);
        out.handbrake = true;
        return out;
    }

                                                       
    float v = plannedSpeed();
    DriverState next = DriverState::Cruise;
    const float follow = in.gap < 1e8f ? std::max(0.0f, std::min(in.gapSpeed + (in.gap - 5.0f) * 0.5f, (in.gap - 3.0f) / 2.0f + in.gapSpeed)) : 1e9f;
    if (follow < v && !quarry_) v = follow, next = DriverState::Follow;
    if (in.junctionHeld && !quarry_ && !lanes_->lanes[std::size_t(lane_)].link) {
        const float stop = float(std::sqrt(2.0 * kBrake * std::max(toLaneEnd() - 1.5, 0.0)));
        if (stop < v) v = stop, next = DriverState::Yield;
    }
    target_ = v;
    if (next != state_) enter(next);

    stuck_ = v > 3.0f && in.speed < 0.5f ? stuck_ + dt : 0.0f;
    if (stuck_ > kStuckTime) {
        enter(DriverState::Crashed);
        timer_ = kCrashTime;                           
        return out;
    }

                                                  
    const double look = pass_.active() ? std::clamp(4. + in.speed * .55, 9., 19.)
                          : in.bike ? std::clamp(2.6 + in.speed * .54, 4., 19.)
                                    : std::clamp(4.0 + in.speed * 0.6, 5.0, 18.0);
    return steerAt(ahead(look), float(look), in, v);
}

}                      
