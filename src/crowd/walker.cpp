#include "crowd/walker.hpp"

#include <algorithm>
#include <cmath>

namespace crowd {

namespace {

glm::vec2 rightOf(glm::vec2 d) { return {-d.y, d.x}; }                      

float yawOf(glm::vec2 d) { return std::atan2(d.x, -d.y); }

}              

Walker::Walker(const traffic::Lanes& walks, int lane, double s, std::uint64_t seed)
    : walks_(&walks), lane_(lane), s_(s), rng_(seed) {
    pace_ = rng_.uniform(1.15f, 1.6f);
    const float room = float(walks.lanes[std::size_t(lane)].halfWidth);
    side_ = rng_.uniform(0.15f, std::max(room - 0.35f, 0.2f));
    pos_ = graphPos();
    yaw_ = yawOf(glm::vec2(walks.lanes[std::size_t(lane)].dir(s)));
}

glm::dvec2 Walker::graphPos() const {
    const traffic::Lane& l = walks_->lanes[std::size_t(lane_)];
    const glm::vec2 d(l.dir(s_));
    // A walker from a wide promenade can turn into a narrow passage.
    // At a one-metre throat there is room for one body on the centre
    // line, including the radius used by the static obstruction sweep.
    const auto offset=std::min(side_,std::max(0.f,float(l.halfWidth)-.35f));
    const float sideways=l.link ? 0.f : (reversing_ ? -offset : offset)-l.roadSide*dodge_;
    return l.point(s_)+glm::dvec2(rightOf(d)*sideways+offset_);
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
        shove_ += d;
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
        if (d < c.halfLength + 2.0f) return true;                          
        const float closing = d > 0.0f ? glm::dot(c.vel, to / d) : 0.0f;
        if (closing > 1.0f && d / closing < seconds) return true;
    }
    return false;
}

bool Walker::inPath(const Threats& t, float minSpeed, float margin, float seconds, glm::vec2* from) const {
    if (!t.cars) return false;
    for (const traffic::Obstacle& c : *t.cars) {
        if (!traffic::sameLevel(c.y, t.y)) continue;
        const glm::vec2 to = relativeTo(c.pos);
        float along = glm::dot(to, c.forward), v = glm::dot(c.vel, c.forward);
        if (v < 0.0f) along = -along, v = -v;               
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
        const glm::vec2 d = relativeTo(c.pos), r = rightOf(c.forward);
        if (std::abs(glm::dot(d, c.forward)) < c.halfLength + 0.3f && std::abs(glm::dot(d, r)) < c.halfWidth + 0.3f) return &c;
    }
    return nullptr;
}

void Walker::keepOutOfCars(const Threats& t) {
    if (!t.cars || down()) return;
    constexpr float kBody = 0.3f;                                     
    for (const traffic::Obstacle& c : *t.cars) {
        if (!traffic::sameLevel(c.y, t.y)) continue;
        const glm::vec2 r = rightOf(c.forward), d = relativeTo(c.pos);
        const glm::vec2 half(c.halfLength + kBody, c.halfWidth + kBody), p(glm::dot(d, c.forward), glm::dot(d, r));
        if (std::abs(p.x) >= half.x || std::abs(p.y) >= half.y) continue;
        glm::vec2 out;
        if (state_ != WalkerState::Pursue && glm::length(vel_) > 0.3f) {
            glm::vec2 side = rightOf(glm::normalize(vel_));
            if (glm::dot(-relativeTo(c.pos), side) > 0.0f) side = -side;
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
        if (!t.clear(pos_, pos_ + glm::dvec2(out))) continue;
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
    const float step = speed * dt;
    if (!t.clear(pos_, pos_ + glm::dvec2(dir * step))) {
        // Keep the side chosen on first contact while following a wall.
        const auto side = freeSide_ == glm::vec2(0) ? rightOf(dir) : freeSide_;
        if (t.clear(pos_, pos_ + glm::dvec2(side * step))) dir = side;
        else if (t.clear(pos_, pos_ - glm::dvec2(side * step))) dir = -side;
        else {
            vel_ = glm::vec2(0.f);
            return;
        }
        freeSide_ = dir;
    } else freeSide_ = glm::vec2(0.f);
    vel_ = dir * speed;
    pos_ += vel_ * dt;
    yaw_ = yawOf(dir);
}

void Walker::turnAround(glm::vec2 forward) {
    double along = 0.;
    const int reverse = walks_->nearest(pos_, -glm::dvec2(forward), 2., along);
    if (reverse >= 0 && reverse != lane_) {
        lane_ = reverse;
        s_ = along;
        reversing_ = false;
    } else reversing_ = !reversing_;
    choice_ = -1;
    dodge_ = holdSide_ = 0.f;
    offset_ = glm::vec2(0);
    offset_ = glm::vec2(pos_ - graphPos());
    yaw_ = yawOf(-forward);
}

void Walker::follow(const Threats& t, const traffic::Lane& lane, float step) {
    if (!sidestepping_) {
        const auto start = s_;
        s_ = std::clamp(s_ + (reversing_ ? -step : step), 0., lane.length());
        auto next = graphPos();
        if (!t.blocked && !t.obstructed) { pos_ = next; return; }
        // Keep the walker rooted through changes of lane width and heading.
        const double gap = glm::distance(next, pos_);
        if (gap > 1.4f * step && gap > .1f) {
            next = pos_ + (next - pos_) * (1.4f * step / gap);
            s_ = start;
        }
        if (t.clear(pos_, next)) { pos_ = next; return; }
        const auto forward = glm::vec2(lane.dir(start)) * (reversing_ ? -1.f : 1.f);
        // Keep the lateral offset alongside a long wall if returning
        // towards the normal walking line would clip it.
        const auto parallel = pos_ + glm::dvec2(forward * step);
        if (s_ != start && next != parallel && t.clear(pos_, parallel)) {
            pos_ = parallel;
            offset_ += glm::vec2(pos_ - next);
            holdSide_ = .5f;
            return;
        }
        // Hold the lane coordinate while searching the walkable width. A
        // short forward probe avoids choosing a dead end behind a post.
        s_ = start;
        const auto right = rightOf(forward);
        const float lateral = glm::dot(glm::vec2(pos_ - lane.point(s_)), right);
        const float room = std::clamp(float(lane.halfWidth) - .27f, .3f, 2.5f);
        for (const float side : {lateral > 0 ? -1.f : 1.f, lateral > 0 ? 1.f : -1.f}) {
            const float available = room - lateral * side;
            for (float move = 0.f; move < available - .02f;) {
                move = std::min(move + .4f, available);
                const auto beside = pos_ + glm::dvec2(right * (move * side));
                if (!t.clear(pos_, beside)) break;
                if (!t.clear(beside, beside + glm::dvec2(forward * .55f))) continue;
                detour_ = beside;
                sidestepping_ = true;
                break;
            }
            if (sidestepping_) break;
        }
        if (!sidestepping_) { turnAround(forward); return; }
    }
    const double distance = glm::distance(detour_, pos_);
    const auto next = distance <= step ? detour_ : pos_ + (detour_ - pos_) * (step / distance);
    if (!t.clear(pos_, next)) { sidestepping_ = false; return; }
    pos_ = next;
    if (distance <= step) {
        sidestepping_ = false;
        offset_ += glm::vec2(pos_ - graphPos());
        holdSide_ = 1.f;
    }
}

void Walker::walk(const Threats& t, float dt) {
    const traffic::Lane* l = &walks_->lanes[std::size_t(lane_)];
                                                                                          
    if (reversing_ && s_ <= 1e-3) reversing_ = false;
    if (!reversing_ && s_ >= l->length() - 1e-3 && l->next.empty()) {
        turnAround(glm::vec2(l->dir(s_)));
        vel_ = glm::vec2(0.0f);
        return;
    }
    if (!reversing_ && s_ >= l->length() - 1e-3 && !l->link) {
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
    } else if (!reversing_ && s_ >= l->length() - 1e-3) {
        lane_ = l->next[0], s_ = 0.0;
        l = &walks_->lanes[std::size_t(lane_)];
    }
    const auto before = pos_;
    follow(t, *l, pace_ * (l->crossing ? 1.3f : 1.f) * dt);
    vel_ = dt > 0.0f ? glm::vec2(pos_ - before) / dt : glm::vec2(0.0f);
    if (glm::length(vel_) > 0.1f) yaw_ = yawOf(vel_);
}

bool Walker::impact(const Threats& t) {
    if (state_ == WalkerState::Down) return false;
    if (const auto* car = hitBy(t)) {
        enter(WalkerState::Down);
        knocked_ = true;
        vel_ = car->vel * .8f;
        return true;
    }
    return false;
}

void Walker::update(const Threats& t, float dt) {
    timer_ += dt;
    knocked_ = false;
    holdSide_ = std::max(0.f, holdSide_ - dt);
    if (holdSide_ <= 0.f) offset_ *= std::exp(-0.6f * dt);
    if (impact(t)) return;
    if (!down() && t.clear(pos_, pos_ + glm::dvec2(shove_))) pos_ += shove_;
    shove_ = glm::vec2(0);

    if (!down()) {
        if (t.pursuit.x < 1e8f) {
            enter(WalkerState::Pursue);
            const glm::vec2 to = -relativeTo(t.pursuit);
            const float remaining = glm::length(to) - t.pursuitStop;
            if (remaining > .001f) moveFree(to, std::min(kRunSpeed, remaining / std::max(dt, .001f)), t, dt);
            else {
                vel_ = glm::vec2(0.0f);
                if (glm::dot(to, to) > 1e-6f) yaw_ = yawOf(to);
            }
            return;
        }
        if (state_ == WalkerState::Pursue) enter(WalkerState::CarryOn);
    }
    switch (state_) {
        case WalkerState::Down:                                          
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

                             
    glm::vec2 threat(1e9f);
    inPath(t, 5.0f, 1.2f, 1.5f, &threat);                                    
    if (glm::length(t.aim) > 0.0f) {
        const glm::vec2 to = relativeTo(t.player);
        if (glm::length(to) < 25.0f && glm::dot(glm::normalize(to), t.aim) > 0.97f) threat = t.player;
    }
    if (glm::length(relativeTo(t.alarm)) < 10.0f) threat = t.alarm;
    if (threat.x < 1e8f) {
        fleeFrom(threat);
        return;
    }

    if (state_ == WalkerState::CarryOn) {                                
        double s = 0.0;
        const int lane = walks_->nearest(pos_, glm::dvec2(0.0), 40.0, s);
        if (lane < 0) {
            vel_ = glm::vec2(0.0f);
            return;
        }
        const auto target=walks_->lanes[std::size_t(lane)].point(s);
        if (glm::length(target - pos_) < 0.6f) {
            lane_ = lane, s_ = s, dodge_ = 0.0f, choice_ = -1;
            reversing_ = sidestepping_ = false;
            offset_ = glm::vec2(0);
            enter(WalkerState::Walk);
        } else {
            moveFree(glm::vec2(target - pos_), pace_, t, dt);
        }
        return;
    }

                                                                                   
    const bool close = inPath(t, 1.0f, 2.2f, 3.0f) && !walks_->lanes[std::size_t(lane_)].crossing;
    if (close && state_ == WalkerState::Walk) enter(WalkerState::Dodge);
    if (state_ == WalkerState::Dodge) {
        const float room = float(walks_->lanes[std::size_t(lane_)].halfWidth);
        dodge_ = std::min(dodge_ + 1.5f * dt, room + 0.6f);                       
        if (timer_ > 1.5f && !close) enter(WalkerState::Walk);
    } else {
        dodge_ = std::max(dodge_ - 0.8f * dt, 0.0f);
    }
    if (state_ == WalkerState::Wait || state_ == WalkerState::Walk || state_ == WalkerState::Dodge) walk(t, dt);
}

void Walker::fleeFrom(glm::vec2 threat) {
    if (down()) return;
    away_ = relativeTo(threat);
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

}                    
