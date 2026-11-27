#include "crowd/crowd.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace crowd {

namespace {

glm::vec3 pickPaint(Rng& r) {
    static constexpr glm::vec3 kPaints[] = {
        {0.9f, 0.45f, 0.05f}, {0.15f, 0.35f, 0.8f}, {0.75f, 0.1f, 0.1f}, {0.2f, 0.6f, 0.25f},
        {0.85f, 0.8f, 0.2f},  {0.55f, 0.25f, 0.7f}, {0.9f, 0.9f, 0.88f}, {0.2f, 0.2f, 0.22f},
        {0.1f, 0.6f, 0.65f},  {0.9f, 0.5f, 0.6f}};
    return r.pick(kPaints);
}

}  // namespace

void Crowd::update(glm::vec3 player, glm::vec2 aim, const std::function<bool(glm::dvec2)>& loaded,
                   const std::vector<traffic::Obstacle>& cars, float dt) {
    if (!walks_) return;
    const glm::vec2 me(player.x, player.z);
    std::erase_if(people_, [&](const Person& p) {
        return glm::distance(p.walker.pos(), me) > kDespawn || !loaded(glm::dvec2(p.walker.pos()));
    });

    Threats t;
    t.cars = &cars;
    t.player = me;
    t.aim = aim;
    for (const Person& p : people_)
        if (p.walker.knockedThisFrame()) t.alarm = p.walker.pos();
    for (Person& p : people_) {
        const float y = p.y;
        t.blocked = [&](glm::vec2 q) {
            const float g = world_.groundBelow(q.x, q.y, y + 3.0f, y - 6.0f);
            return g > y + 0.6f;
        };
        p.walker.update(t, dt);
        const glm::vec2 q = p.walker.pos();
        const float g = world_.groundBelow(q.x, q.y, p.y + 1.5f, p.y - 6.0f);
        if (g > p.y - 5.9f) p.y = g;
        p.animator.update(p.walker.motion(), dt);
    }
    spawn(player, loaded);
}

void Crowd::spawn(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded) {
    if (int(people_.size()) >= kWalkers) return;
    Rng r(rng::hash(seed_, 0x9ED, std::int64_t(spawned_++)));
    const grid::CellCoord centre = grid::cellAt(player.x, player.z);
    for (int tries = 0; tries < 6; ++tries) {
        const grid::CellCoord cell{centre.x + r.range(-1, 1), centre.z + r.range(-1, 1)};
        const auto it = walks_->byCell.find(traffic::cellKey(cell));
        if (it == walks_->byCell.end() || it->second.empty()) continue;
        const int lane = it->second[r.below(std::uint32_t(it->second.size()))];
        const traffic::Lane& l = walks_->lanes[std::size_t(lane)];
        if (l.length() < 4.0) continue;
        const double s = double(r.uniform(1.0f, float(l.length()) - 1.0f));
        const glm::dvec2 p = l.point(s);
        const float dist = glm::distance(glm::vec2(p), glm::vec2(player.x, player.z));
        if (dist < kSpawnNear || dist > kSpawnFar || !loaded(p)) continue;
        bool clear = true;
        for (const Person& o : people_) clear = clear && glm::distance(o.walker.pos(), glm::vec2(p)) > 3.0f;
        if (!clear) continue;
        const float y = world_.groundBelow(float(p.x), float(p.y), player.y + 100.0f, player.y - 100.0f);
        people_.push_back({Walker(*walks_, lane, s, rng::hash(seed_, 0x3A1C, std::int64_t(spawned_))),
                           anim::Animator(rig_), y, pickPaint(r)});
        return;
    }
}

void Crowd::obstacles(std::vector<traffic::Obstacle>& out) const {
    for (const Person& p : people_) {
        const float y = p.walker.yaw();
        out.push_back({p.walker.pos(), {std::sin(y), -std::cos(y)}, p.walker.velocity(), 0.4f, 0.4f});
    }
}

void Crowd::draws(std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints, std::vector<glm::vec4>& tints) const {
    std::vector<glm::mat4> one;
    for (const Person& p : people_) {
        one.clear();
        p.animator.skin(p.walker.yaw(), one);
        one.back() = glm::mat4(0.0f);  // no item
        joints.insert(joints.end(), one.begin(), one.end());
        feet.push_back({p.walker.pos().x, p.y, p.walker.pos().y});
        tints.push_back(glm::vec4(p.paint, 1.0f));
    }
}

}  // namespace crowd
