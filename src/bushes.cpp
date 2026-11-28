#include "bushes.hpp"

#include <algorithm>
#include <cmath>

namespace phys {
namespace {

// The point of box o (xz) nearest p, and whether p is inside it.
glm::vec2 nearestOnBox(const traffic::Obstacle& o, glm::vec2 p, bool& inside) {
    const glm::vec2 f = o.forward, r(f.y, -f.x), d = p - o.pos;
    const float a = glm::dot(d, f), b = glm::dot(d, r);
    inside = std::abs(a) < o.halfLength && std::abs(b) < o.halfWidth;
    if (!inside) return o.pos + f * std::clamp(a, -o.halfLength, o.halfLength) + r * std::clamp(b, -o.halfWidth, o.halfWidth);
    // Inside: out through the nearer side (not the ends, so a bush goes to the side).
    return o.pos + f * a + r * (b >= 0.0f ? o.halfWidth : -o.halfWidth);
}

}  // namespace

void Bushes::add(grid::CellCoord cell, const std::vector<gen::ColliderPost>& bushes) {
    const glm::dvec2 o = grid::cellOrigin(cell);
    std::vector<Bush>& v = cells_[grid::key(cell)];
    v.clear();
    for (const gen::ColliderPost& p : bushes) {
        Bush b;
        b.base = glm::vec3(float(o.x) + p.base.x, p.base.y, float(o.y) + p.base.z);
        b.radius = p.radius, b.height = p.height;
        v.push_back(b);
    }
}

void Bushes::remove(grid::CellCoord cell) { cells_.erase(grid::key(cell)); }

std::size_t Bushes::count() const {
    std::size_t n = 0;
    for (const auto& [key, v] : cells_) n += v.size();
    return n;
}

std::vector<float> Bushes::update(const std::vector<traffic::Obstacle>& pushers, float dt) {
    std::vector<float> slow(pushers.size(), 0.0f);
    if (dt <= 0.0f) return slow;
    for (auto& [key, v] : cells_)
        for (Bush& b : v) {
            const glm::vec2 rest(b.base.x, b.base.z);
            bool touched = false;
            for (std::size_t i = 0; i < pushers.size(); ++i) {
                const traffic::Obstacle& o = pushers[i];
                if (std::abs(o.y - b.base.y) > 1.5f) continue;
                const glm::vec2 ball = rest + b.off;
                if (glm::length(ball - o.pos) > std::max(o.halfLength, o.halfWidth) + b.radius + 0.1f) continue;
                bool inside = false;
                const glm::vec2 q = nearestOnBox(o, ball, inside), d = ball - q;
                const float dist = glm::length(d);
                if (!inside && dist >= b.radius) continue;
                touched = true;
                const glm::vec2 n = inside ? glm::normalize(q - ball + glm::vec2(1e-6f, 0.0f)) : d / std::max(dist, 1e-6f);
                b.off = q + n * b.radius - rest;
                b.vel = n * std::max(glm::dot(o.vel, n), 0.0f) + b.vel - n * glm::dot(b.vel, n);
                const float speed = glm::length(o.vel);
                if (b.free > 0.5f && speed > 3.0f) slow[i] += std::min(speed * kSlow, kMaxSlow);
            }
            b.free = touched ? 0.0f : b.free + dt;
            if (!touched) {  // the spring (semi-implicit), gliding to a stop
                if (b.still()) continue;
                b.vel += (-kStiffness * b.off - kDamping * b.vel) * dt;
                b.off += b.vel * dt;
                if (glm::length(b.off) < 0.003f && glm::length(b.vel) < 0.01f) b.off = b.vel = glm::vec2(0.0f);
            }
            const float most = kMaxBend * b.height, l = glm::length(b.off);
            if (l > most) b.off *= most / l;
        }
    return slow;
}

void Bushes::bends(glm::vec3 focus, std::size_t max, std::vector<BushBend>& out) const {
    std::vector<std::pair<float, BushBend>> all;
    for (const auto& [key, v] : cells_)
        for (const Bush& b : v)
            if (glm::length(b.off) > 0.01f)
                all.push_back({glm::length(b.base - focus), {glm::dvec3(b.base), b.height, b.off}});
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (std::size_t i = 0; i < all.size() && i < max; ++i) out.push_back(all[i].second);
}

}  // namespace phys
