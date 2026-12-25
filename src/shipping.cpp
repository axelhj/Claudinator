#include "shipping.hpp"

#include "plan.hpp"
#include "rng.hpp"
#include "sea.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace sea {
namespace {

glm::dvec2 rounded(glm::dvec2 a, glm::dvec2 b, glm::dvec2 c, glm::dvec2 d, double t) {
    return 0.5 * (2.0 * b + (c - a) * t + (2.0 * a - 5.0 * b + 4.0 * c - d) * (t * t) +
                  (3.0 * b - a - 3.0 * c + d) * (t * t * t));
}

bool navigable(const town::Plan& plan, glm::dvec2 at, glm::dvec2 along, gen::BoatSize size) {
    const glm::dvec2 across(along.y, -along.x);
    for (double u : {-0.42, 0.0, 0.42})
        for (double v : {-0.43, 0.43}) {
            const glm::dvec2 p = at + along * (u * size.length) + across * (v * size.beam);
            if (!plan.bounds().contains(grid::cellAt(p.x, p.y)) || plan.island().ground(p) > -size.draft - 0.4) return false;
        }
    return true;
}

BoatRoute route(const town::Plan& plan, const town::Harbour& h, gen::BoatKind kind, float speed,
                std::span<const glm::dvec2> control, std::uint64_t seed) {
    const gen::BoatSize size = gen::boatSize(kind);
    for (const double offset : {0.0, 65.0, 155.0, 310.0, 570.0, 920.0}) {
        BoatRoute r{kind, seed, speed, 0.0, {}, {0.0}};
        const std::size_t n = control.size();
        for (std::size_t i = 0; i < n; ++i) {
            const glm::dvec2 a = control[(i + n - 1) % n], b = control[i], c = control[(i + 1) % n], d = control[(i + 2) % n];
            const int steps = std::max(5, int(std::ceil(glm::distance(b, c) / 12.0)));
            for (int j = 0; j < steps; ++j) {
                const auto p = rounded(a, b, c, d, double(j) / steps);
                r.path.push_back(h.at(p.x, p.y + offset));
            }
        }
        r.path.push_back(r.path.front());
        bool clear = true;
        for (std::size_t i = 1; i < r.path.size(); ++i) {
            const auto a = r.path[i - 1], b = r.path[i];
            const double length = glm::distance(a, b);
            if (length <= 1e-6 || !navigable(plan, a, (b - a) / length, size)) {
                clear = false;
                break;
            }
            r.arc.push_back(r.arc.back() + length);
        }
        if (clear) {
            r.phase = r.arc.back() * (kind == gen::BoatKind::Motor ? 0.045 : 0.014);
            return r;
        }
    }
    return {kind, seed, speed, 0.0, {}, {}};
}

}              

BoatDraw boatAt(gen::BoatKind kind, std::uint64_t seed, glm::dvec2 p, glm::dvec2 forward, float seconds) {
    const auto size = gen::boatSize(kind);
    const glm::dvec2 right(forward.y, -forward.x);
    const auto lift = [&](glm::dvec2 dir, float distance) {
        const glm::dvec2 delta = dir * double(distance);
        return (height(p + delta, seconds) - height(p - delta, seconds)) / (2.0f * distance);
    };
    const glm::vec3 f = glm::normalize(glm::vec3(float(forward.x), lift(forward, size.length * 0.44f), float(forward.y)));
    const glm::vec3 r(float(right.x), lift(right, size.beam * 0.43f), float(right.y));
    const auto up = glm::normalize(glm::cross(f, r));
    return {kind, seed, {p.x, height(p, seconds), p.y},
            {glm::vec4(glm::cross(up, f), 0.0f), glm::vec4(up, 0.0f), glm::vec4(f, 0.0f), {0, 0, 0, 1}}};
}

glm::dvec2 BoatRoute::at(double distance) const {
    const double s = glm::mod(distance, arc.back());
    const std::size_t i = std::size_t(std::upper_bound(arc.begin(), arc.end(), s) - arc.begin() - 1);
    return glm::mix(path[i], path[i + 1], (s - arc[i]) / (arc[i + 1] - arc[i]));
}

BoatDraw BoatRoute::pose(float seconds) const {
    const double s = phase + double(seconds) * speed;
    return boatAt(kind, seed, at(s), glm::normalize(at(s + 2.0) - at(s - 2.0)), seconds);
}

Shipping::Shipping(const town::Plan& plan) {
    constexpr std::array<glm::dvec2, 8> cargo{{{-112, 121}, {122, 121}, {319, 229}, {645, 384},
        {417, 695}, {-161, 788}, {-574, 580}, {-415, 293}}};
    constexpr std::array<glm::dvec2, 7> sail{{{-72, 103}, {73, 110}, {189, 184}, {153, 322},
        {-96, 404}, {-254, 289}, {-198, 180}}};
    constexpr std::array<glm::dvec2, 7> motor{{{94, 103}, {173, 113}, {235, 206}, {217, 418},
        {-110, 482}, {-237, 314}, {-153, 154}}};
    for (const auto& h : plan.harbours()) {
        const auto add = [&](gen::BoatKind kind, float speed, auto points, int index) {
            auto r = route(plan, h, kind, speed, points, rng::hash(plan.seed(), 0x5E4, index));
            // A harbour tucked into a bay may have no room for the open-sea circuit.
            for (double scale : {.72, .50, .34}) {
                if (!r.path.empty()) break;
                auto compact = points;
                for (auto& p : compact) p = glm::dvec2(p.x * scale, 120. + (p.y - 120.) * scale);
                r = route(plan, h, kind, speed, compact, r.seed);
            }
            // Try either side of the harbour mouth when a headland
            // or shoal obstructs the centre of the normal turning basin.
            for (double shift : {-260.,260.,-540.,540.,-880.,880.,-1320.,1320.}) {
                if (!r.path.empty()) break;
                auto alternate = points;
                for (auto& p : alternate) p = glm::dvec2(shift + p.x*.46, 120. + (p.y-120.)*.46);
                r = route(plan,h,kind,speed,alternate,r.seed);
            }
            if (!r.path.empty()) routes_.push_back(std::move(r));
        };
        if (h.terminal()) add(gen::BoatKind::Freighter, 7.6f, cargo, 0);
        else {
            add(gen::BoatKind::Sail, 3.7f, sail, 1);
            add(gen::BoatKind::Motor, 9.0f, motor, 2);
        }
    }
}

std::optional<MotorTransfer> Shipping::takeMotor(glm::dvec3 from, glm::vec3 velocity, float seconds) {
    auto nearest = routes_.end();
    std::optional<MotorTransfer> transfer;
    double reach = 6.0;
    for (auto it = routes_.begin(); it != routes_.end(); ++it) {
        if (it->kind != gen::BoatKind::Motor) continue;
        const BoatDraw pose = it->pose(seconds);
        const auto speed = glm::vec3(pose.rotation[2]) * float(it->speed);
        const double distance = glm::distance(pose.origin, from);
        if (distance > reach || std::abs(pose.origin.y - from.y) > 1.0 ||
            glm::length(glm::vec2(speed.x - velocity.x, speed.z - velocity.z)) > 3.5f) continue;
        reach = distance;
        nearest = it;
        transfer = MotorTransfer{pose, speed};
    }
    if (transfer) routes_.erase(nearest);
    return transfer;
}

void Shipping::draws(glm::dvec3 eye, float seconds, std::vector<BoatDraw>& out) const {
    for (const auto& r : routes_) {
        const auto pose = r.pose(seconds);
        const double range = r.kind == gen::BoatKind::Freighter ? 6500.0 : 1600.0;
        if (glm::distance(pose.origin, eye) < range) out.push_back(pose);
    }
}

}                  
