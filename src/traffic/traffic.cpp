#include "traffic/traffic.hpp"

#include "gen/parking.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace traffic {

namespace {

Obstacle obstacleOf(const phys::Vehicle& v) {
    const glm::mat4 b = v.body(1.0f);
    const glm::vec3 vel = v.velocity();
    return {{b[3].x, b[3].z}, glm::normalize(glm::vec2(b[2].x, b[2].z) + glm::vec2(0.0f, 1e-6f)),
            {vel.x, vel.z}, v.spec().half.z, v.spec().half.x};
}

// True if world xz point p lies within the obstacle's box grown by `margin`.
bool inside(const Obstacle& o, glm::vec2 p, float margin) {
    const glm::vec2 d = p - o.pos, right(-o.forward.y, o.forward.x);
    return std::abs(glm::dot(d, o.forward)) < o.halfLength + 0.5f &&
           std::abs(glm::dot(d, right)) < o.halfWidth + margin;
}

}  // namespace

Traffic::~Traffic() { cars_.clear(); }

Sense Traffic::sense(Car& c, const std::vector<Obstacle>& all, int self) {
    const phys::Vehicle& v = *c.vehicle;
    const glm::mat4 b = v.body(1.0f);
    Sense s;
    s.pos = {b[3].x, b[3].z};
    s.forward = glm::normalize(glm::vec2(b[2].x, b[2].z) + glm::vec2(0.0f, 1e-6f));
    s.speed = v.forwardSpeed();
    s.upright = b[1].y > 0.5f;
    // Walk the route ahead; the first point inside something is the gap.
    Driver& d = c.driver;
    const float front = v.spec().half.z;
    for (float a = front + 0.5f; a < 40.0f && s.gap > 1e8f; a += 1.5f) {
        const glm::vec2 p(d.ahead(double(a)));
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (int(i) == self || !inside(all[i], p, 0.9f)) continue;
            s.gap = std::max(a - front - 0.5f, 0.0f);
            s.gapSpeed = glm::dot(all[i].vel, s.forward);
            break;
        }
    }
    return s;
}

void Traffic::update(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                     const std::vector<Obstacle>& others, float dt) {
    if (!lanes_) return;
    const glm::vec2 me(player.x, player.z);
    // Remove: far, ground gone, or wrecked a while and not close.
    std::erase_if(cars_, [&](Car& c) {
        const glm::vec3 p = c.vehicle->position();
        const float dist = glm::distance(glm::vec2(p.x, p.z), me);
        const bool wrecked = c.wrecked > 8.0f && dist > 40.0f;
        const bool gone = dist > kDespawn || !loaded({p.x, p.z}) || p.y < -50.0f || wrecked;
        if (gone)
            for (auto it = held_.begin(); it != held_.end();)
                it = it->second == c.id ? held_.erase(it) : std::next(it);
        return gone;
    });

    std::vector<Obstacle> all;
    for (const Car& c : cars_) all.push_back(obstacleOf(*c.vehicle));
    all.insert(all.end(), others.begin(), others.end());

    // The chase: hunt the player; caught after staying close.
    bool near = false, any = false;
    for (Car& c : cars_) {
        if (!c.chaser) continue;
        any = true;
        c.driver.chase(chase_ ? std::optional<glm::dvec2>(glm::dvec2(me)) : std::nullopt);
        const glm::vec3 p = c.vehicle->position();
        near = near || glm::distance(glm::vec2(p.x, p.z), me) < kCaughtReach;
        if (!chase_) c.chaser = false;
    }
    caught_ = chase_ && near ? caught_ + dt : std::max(caught_ - dt, 0.0f);
    lost_ = any ? 0.0f : lost_ + dt;
    if (chase_ && !any && lost_ > kChaserRespawn) spawn(player, loaded, all, true);

    for (std::size_t i = 0; i < cars_.size(); ++i) {
        Car& c = cars_[i];
        Sense s = sense(c, all, int(i));
        // Junctions: hold the next one when close; release what is behind.
        const int node = c.driver.nextJunction();
        const bool onLink = lanes_->lanes[std::size_t(c.driver.lane())].link;
        for (auto it = held_.begin(); it != held_.end();)
            it = it->second == c.id && it->first != node ? held_.erase(it) : std::next(it);
        if (node >= 0 && (onLink || c.driver.toLaneEnd() < 15.0)) {
            const auto it = held_.find(node);
            if (it == held_.end() || it->second == c.id || c.waiting > kJunctionPatience) {
                held_[node] = c.id;
                c.waiting = 0.0f;
            } else {
                s.junctionHeld = true;
                c.waiting += dt;
            }
        }
        if (c.chaser) s.gap = 1e9f;  // rams whatever is there
        c.input = c.driver.update(s, dt);
        c.wrecked = c.driver.state() == DriverState::Crashed ? c.wrecked + dt : 0.0f;
    }
    spawn(player, loaded, all, false);
}

void Traffic::setChase(bool on) {
    if (on && !chase_) lost_ = 1e9f;  // the first chaser comes at once
    chase_ = on;
    if (!on) caught_ = 0.0f;
}

std::optional<glm::vec2> Traffic::chaser() const {
    for (const Car& c : cars_)
        if (c.chaser) {
            const glm::vec3 p = c.vehicle->position();
            return glm::vec2(p.x, p.z);
        }
    return std::nullopt;
}

void Traffic::spawn(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                    const std::vector<Obstacle>& all, bool chaser) {
    if (int(cars_.size()) >= kCars && !chaser) return;
    Rng r(rng::hash(seed_, 0x7AFF1C, std::int64_t(spawned_++)));
    const grid::CellCoord centre = grid::cellAt(player.x, player.z);
    for (int tries = 0; tries < 6; ++tries) {
        const grid::CellCoord cell{centre.x + r.range(-1, 1), centre.z + r.range(-1, 1)};
        const auto it = lanes_->byCell.find((std::uint64_t(std::uint32_t(cell.x)) << 32) | std::uint32_t(cell.z));
        if (it == lanes_->byCell.end() || it->second.empty()) continue;
        const int lane = it->second[r.below(std::uint32_t(it->second.size()))];
        const Lane& l = lanes_->lanes[std::size_t(lane)];
        if (l.length() < 12.0) continue;
        const double s = double(r.uniform(4.0f, float(l.length()) - 4.0f));
        const glm::dvec2 p = l.point(s);
        const float dist = glm::distance(glm::vec2(p), glm::vec2(player.x, player.z));
        if (dist < kSpawnNear || dist > kSpawnFar || !loaded(p)) continue;
        bool clear = true;
        for (const Obstacle& o : all) clear = clear && glm::distance(o.pos, glm::vec2(p)) > 15.0f;
        if (!clear) continue;
        const float y = world_.groundBelow(float(p.x), float(p.y), player.y + 200.0f, player.y - 200.0f);
        const glm::dvec2 d = l.dir(s);
        const gen::Model model = chaser ? gen::Model::Sedan : gen::pickModel(r, r.chance(0.2f));
        const gen::CarSpec spec = gen::carSpec(model);
        const glm::vec3 paint = chaser ? glm::vec3(0.02f, 0.02f, 0.025f) : gen::pickPaint(r);
        cars_.push_back({std::make_unique<phys::Vehicle>(world_, spec, glm::vec3(float(p.x), y + 0.1f, float(p.y)),
                                                         float(std::atan2(d.x, d.y))),
                         Driver(*lanes_, lane, s, spec.wheelbase, rng::hash(seed_, 0xD21E, std::int64_t(spawned_))),
                         model, paint, {}, 0.0f, 0.0f, int(spawned_), chaser});
        if (chaser) cars_.back().driver.chase(glm::dvec2(player.x, player.z));
        return;
    }
}

void Traffic::drive(float dt) {
    for (Car& c : cars_) c.vehicle->drive(c.input, dt);
}

void Traffic::afterStep() {
    for (Car& c : cars_) c.vehicle->afterStep();
}

void Traffic::draws(float alpha, std::vector<VehicleDraw>& out) const {
    for (const Car& c : cars_) {
        VehicleDraw d;
        d.model = c.model;
        d.paint = c.paint;
        glm::mat4 body = c.vehicle->body(alpha);
        d.origin = glm::dvec3(body[3]);
        body[3] = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        d.joints[0] = body;
        const std::array<glm::mat4, 4> wheels = c.vehicle->wheels();
        for (std::size_t i = 0; i < 4; ++i) d.joints[i + 1] = body * wheels[i];
        out.push_back(d);
    }
}

void Traffic::obstacles(std::vector<Obstacle>& out) const {
    for (const Car& c : cars_) out.push_back(obstacleOf(*c.vehicle));
}

}  // namespace traffic
