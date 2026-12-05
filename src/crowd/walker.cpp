#include "crowd/walker.hpp"

#include <algorithm>
#include <cmath>

namespace crowd {

namespace {

glm::vec2 rightOf(glm::vec2 d) { return {-d.y, d.x}; }  // as traffic::Lanes

float yawOf(glm::vec2 d) { return std::atan2(d.x, -d.y); }

}  // namespace

Walker::Walker(const traffic::Lanes& walks, int lane, double s, std::uint64_t seed)
    : walks_(&walks), lane_(lane), s_(s), rng_(seed) {
    pace_ = rng_.uniform(1.15f, 1.6f);
    const float room = float(walks.lanes[std::size_t(lane)].halfWidth);
    side_ = rng_.uniform(0.15f, std::max(room - 0.35f, 0.2f));
    pos_ = graphPos();
    yaw_ = yawOf(glm::vec2(walks.lanes[std::size_t(lane)].dir(s)));
}

glm::vec2 Walker::graphPos() const {
    const traffic::Lane& l = walks_->lanes[std::size_t(lane_)];
    const glm::vec2 d(l.dir(s_));
    return glm::vec2(l.point(s_)) + rightOf(d) * (l.link ? 0.0f : side_ - l.roadSide * dodge_) + offset_;
}

void Walker::knock(glm::vec2 vel) {
    if (down()) return;
    enter(WalkerState::Down);
    knocked_ = true;
    vel_ = vel;
}

void Walker::lie(glm::vec2 pos) {
    if (state_ != WalkerState::Down) enter(WalkerState::Down);
    pos_ = pos;
    vel_ = glm::vec2(0.0f);
    timer_ = 0.0f;
}

void Walker::standUp(glm::vec2 pos, float yaw, bool front) {
    enter(WalkerState::GetUp);
    pos_ = pos, yaw_ = yaw, front_ = front;
    vel_ = offset_ = glm::vec2(0.0f);
}

void Walker::stepOut(glm::vec2 pos, float yaw) {
    enter(WalkerState::CarryOn);
    pos_ = pos, yaw_ = yaw;
    vel_ = offset_ = glm::vec2(0.0f);
}

void Walker::shove(glm::vec2 d) {
    if (state_ == WalkerState::Walk || state_ == WalkerState::Wait || state_ == WalkerState::Dodge) {
        offset_ += d;
        if (glm::length(offset_) > 0.9f) offset_ = glm::normalize(offset_) * 0.9f;
    } else if (!down()) {
        pos_ += d;
    }
}

bool Walker::carComing(glm::vec2 a, glm::vec2 b, float seconds, const Threats& t) const {
    if (!t.cars) return false;
    for (const traffic::Obstacle& c : *t.cars) {
        if (!traffic::sameLevel(c.y, t.y)) continue;
        const glm::vec2 ab = b - a;
        const float u = glm::dot(ab, ab) > 0.0f ? std::clamp(glm::dot(c.pos - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f) : 0.0f;
        const glm::vec2 near = a + ab * u, to = near - c.pos;
        const float d = glm::length(to);
        if (d < c.halfLength + 2.0f) return true;  // on it, or about to be
        const float closing = d > 0.0f ? glm::dot(c.vel, to / d) : 0.0f;
        if (closing > 1.0f && d / closing < seconds) return true;
    }
    return false;
}

bool Walker::inPath(const Threats& t, float minSpeed, float margin, float seconds, glm::vec2* from) const {
    if (!t.cars) return false;
    for (const traffic::Obstacle& c : *t.cars) {
        if (!traffic::sameLevel(c.y, t.y)) continue;
        const glm::vec2 to = pos_ - c.pos;
        float along = glm::dot(to, c.forward), v = glm::dot(c.vel, c.forward);
        if (v < 0.0f) along = -along, v = -v;  // backing up
        if (v < minSpeed || std::abs(glm::dot(to, rightOf(c.forward))) > c.halfWidth + margin) continue;
        if (along > -c.halfLength && along < c.halfLength + v * seconds) {
            if (from) *from = c.pos;
            return true;
        }
    }
    return false;
}

const traffic::Obstacle* Walker::hitBy(const Threats& t) const {
    if (!t.cars) return nullptr;
    for (const traffic::Obstacle& c : *t.cars) {
        if (!traffic::sameLevel(c.y, t.y)) continue;
        if (glm::length(c.vel) < 3.0f) continue;
        const glm::vec2 d = pos_ - c.pos, r = rightOf(c.forward);
        if (std::abs(glm::dot(d, c.forward)) < c.halfLength + 0.3f && std::abs(glm::dot(d, r)) < c.halfWidth + 0.3f) return &c;
    }
    return nullptr;
}

void Walker::keepOutOfCars(const Threats& t) {
    if (!t.cars || down()) return;
    constexpr float kBody = 0.3f;  // the walker's radius and a little
    for (const traffic::Obstacle& c : *t.cars) {
        if (!traffic::sameLevel(c.y, t.y)) continue;
        const glm::vec2 r = rightOf(c.forward), d = pos_ - c.pos;
        const glm::vec2 half(c.halfLength + kBody, c.halfWidth + kBody), p(glm::dot(d, c.forward), glm::dot(d, r));
        if (std::abs(p.x) >= half.x || std::abs(p.y) >= half.y) continue;
        glm::vec2 out;
        if (glm::length(vel_) > 0.3f) {  // walking: round the car, sideways to the way
            glm::vec2 side = rightOf(glm::normalize(vel_));
            if (glm::dot(c.pos - pos_, side) > 0.0f) side = -side;
            const glm::vec2 u(glm::dot(side, c.forward), glm::dot(side, r));
            float exit = 1e9f;
            for (int k = 0; k < 2; ++k)
                if (std::abs(u[k]) > 1e-4f) exit = std::min(exit, (half[k] - (u[k] > 0.0f ? p[k] : -p[k])) / std::abs(u[k]));
            out = side * (exit + 0.02f);
        } else if (half.x - std::abs(p.x) < half.y - std::abs(p.y)) {
            out = c.forward * ((p.x > 0.0f ? 1.0f : -1.0f) * (half.x - std::abs(p.x)) + (p.x > 0.0f ? 0.02f : -0.02f));
        } else {
            out = r * ((p.y > 0.0f ? 1.0f : -1.0f) * (half.y - std::abs(p.y)) + (p.y > 0.0f ? 0.02f : -0.02f));
        }
        pos_ += out;
        if (state_ == WalkerState::Walk || state_ == WalkerState::Wait || state_ == WalkerState::Dodge) {
            offset_ += out;
            if (glm::length(offset_) > 4.0f) offset_ = glm::normalize(offset_) * 4.0f;
        }
    }
}

void Walker::moveFree(glm::vec2 dir, float speed, const Threats& t, float dt) {
    if (glm::length(dir) < 1e-4f) {
        vel_ = glm::vec2(0.0f);
        return;
    }
    dir = glm::normalize(dir);
    const glm::vec2 next = pos_ + dir * speed * dt;
    if (t.blocked && t.blocked(next)) {  // slide along: try the two sideways ways
        const glm::vec2 side = rightOf(dir);
        for (const glm::vec2 alt : {glm::normalize(dir + side), glm::normalize(dir - side)})
            if (!t.blocked(pos_ + alt * speed * dt)) {
                dir = alt;
                break;
            }
        if (t.blocked(pos_ + dir * speed * dt)) {
            vel_ = glm::vec2(0.0f);
            return;
        }
    }
    vel_ = dir * speed;
    pos_ += vel_ * dt;
    yaw_ = yawOf(dir);
}

void Walker::walk(const Threats& t, float dt) {
    const traffic::Lane* l = &walks_->lanes[std::size_t(lane_)];
    // At the end of a walkway, choose the way on (corners rather than crossings, mostly).
    if (s_ >= l->length() - 1e-3 && !l->link) {
        if (l->next.empty()) {  // nowhere to go: turn round on the spot
            vel_ = glm::vec2(0.0f);
            return;
        }
        if (choice_ < 0) {
            choice_ = l->next[rng_.below(std::uint32_t(l->next.size()))];
            for (int tries = 0; tries < 2 && walks_->lanes[std::size_t(choice_)].crossing; ++tries)
                choice_ = l->next[rng_.below(std::uint32_t(l->next.size()))];
        }
        const int pick = choice_;
        const traffic::Lane& link = walks_->lanes[std::size_t(pick)];
        const bool patient = state_ != WalkerState::Wait || timer_ < kPatience;
        const float across = float(link.length()) / (1.3f * pace_) + 1.5f;
        if (link.crossing && patient && carComing(glm::vec2(link.pts.front()), glm::vec2(link.pts.back()), across, t)) {
            if (state_ != WalkerState::Wait) enter(WalkerState::Wait);
            vel_ = glm::vec2(0.0f);
            return;
        }
        if (state_ == WalkerState::Wait) enter(WalkerState::Walk);
        lane_ = pick, s_ = 0.0, choice_ = -1;
        l = &link;
    } else if (s_ >= l->length() - 1e-3) {
        lane_ = l->next[0], s_ = 0.0;
        l = &walks_->lanes[std::size_t(lane_)];
    }
    const glm::vec2 before = pos_;
    s_ = std::min(s_ + double(pace_ * (l->crossing ? 1.3f : 1.0f) * dt), l->length());  // hurry across
    pos_ = graphPos();
    vel_ = dt > 0.0f ? (pos_ - before) / dt : glm::vec2(0.0f);
    if (glm::length(vel_) > 0.1f) yaw_ = yawOf(vel_);
}

void Walker::update(const Threats& t, float dt) {
    timer_ += dt;
    knocked_ = false;
    offset_ *= std::exp(-0.6f * dt);
    if (state_ != WalkerState::Down && state_ != WalkerState::GetUp)
        if (const traffic::Obstacle* car = hitBy(t)) {
            enter(WalkerState::Down);
            knocked_ = true;
            vel_ = car->vel * 0.8f + rightOf(car->forward) * (glm::dot(pos_ - car->pos, rightOf(car->forward)) > 0.0f ? 2.0f : -2.0f);
        }

    if (!down()) {
        if (t.pursuit.x < 1e8f) {
            enter(WalkerState::Pursue);
            const glm::vec2 to = t.pursuit - pos_;
            if (glm::length(to) > t.pursuitStop) moveFree(to, kRunSpeed, t, dt);
            else {
                vel_ = glm::vec2(0.0f);
                if (glm::dot(to, to) > 1e-6f) yaw_ = yawOf(to);
            }
            return;
        }
        if (state_ == WalkerState::Pursue) enter(WalkerState::CarryOn);
    }
    switch (state_) {
        case WalkerState::Down:  // thrown, sliding to a stop, then lying
            pos_ += vel_ * dt;
            vel_ *= std::exp(-4.0f * dt);
            if (timer_ > kDownTime) enter(WalkerState::GetUp), front_ = false;
            return;
        case WalkerState::GetUp:
            vel_ = glm::vec2(0.0f);
            if (timer_ > (front_ ? kGetUpFrontTime : kGetUpTime)) enter(WalkerState::CarryOn);
            return;
        case WalkerState::Flee:
            moveFree(away_, kRunSpeed, t, dt);
            if (timer_ > kFleeTime) enter(WalkerState::CarryOn);
            return;
        default:
            break;
    }

    // Something to run from?
    glm::vec2 threat(1e9f);
    inPath(t, 5.0f, 1.2f, 1.5f, &threat);  // a fast car about to run us down
    if (glm::length(t.aim) > 0.0f) {
        const glm::vec2 to = pos_ - t.player;
        if (glm::length(to) < 25.0f && glm::dot(glm::normalize(to), t.aim) > 0.97f) threat = t.player;
    }
    if (glm::length(t.alarm - pos_) < 10.0f) threat = t.alarm;
    if (threat.x < 1e8f) {
        fleeFrom(threat);
        return;
    }

    if (state_ == WalkerState::CarryOn) {  // back to the nearest walkway
        double s = 0.0;
        const int lane = walks_->nearest(glm::dvec2(pos_), glm::dvec2(0.0), 40.0, s);
        if (lane < 0) {
            vel_ = glm::vec2(0.0f);
            return;
        }
        const glm::vec2 target(walks_->lanes[std::size_t(lane)].point(s));
        if (glm::length(target - pos_) < 0.6f) {
            lane_ = lane, s_ = s, dodge_ = 0.0f, choice_ = -1;
            enter(WalkerState::Walk);
        } else {
            moveFree(target - pos_, pace_, t, dt);
        }
        return;
    }

    // Dodge: a car will pass close - step to the far side of the sidewalk a while.
    const bool close = inPath(t, 1.0f, 2.2f, 3.0f) && !walks_->lanes[std::size_t(lane_)].crossing;
    if (close && state_ == WalkerState::Walk) enter(WalkerState::Dodge);
    if (state_ == WalkerState::Dodge) {
        const float room = float(walks_->lanes[std::size_t(lane_)].halfWidth);
        dodge_ = std::min(dodge_ + 1.5f * dt, room + 0.6f);  // away from the road
        if (timer_ > 1.5f && !close) enter(WalkerState::Walk);
    } else {
        dodge_ = std::max(dodge_ - 0.8f * dt, 0.0f);
    }
    if (state_ == WalkerState::Wait || state_ == WalkerState::Walk || state_ == WalkerState::Dodge) walk(t, dt);
}

void Walker::fleeFrom(glm::vec2 threat) {
    if (down()) return;
    away_ = pos_ - threat;
    if (glm::length(away_) < 1e-3f) away_ = rightOf(glm::vec2(std::sin(yaw_), -std::cos(yaw_)));
    enter(WalkerState::Flee);
}

anim::MotionInput Walker::motion() const {
    anim::MotionInput m;
    m.speed = glm::length(vel_);
    if (state_ == WalkerState::Down) m.act = anim::Act::Down, m.speed = 0.0f;
    if (state_ == WalkerState::GetUp) m.act = front_ ? anim::Act::GetUpFront : anim::Act::GetUp, m.speed = 0.0f;
    return m;
}

}  // namespace crowd
