#include "boats.hpp"

#include "plan.hpp"
#include "rng.hpp"
#include "sea.hpp"
#include "shipping.hpp"

#include <algorithm>
#include <cmath>

namespace sea {

glm::dvec2 slip(const town::Harbour& marina, gen::BoatKind kind) {
    return marina.at(kind == gen::BoatKind::Sail ? 13.9 : -22.1, 81.5);
}

Boats::Boats(phys::World& world, const town::Plan& plan) : world_(world), plan_(plan) {
    for (const auto& harbour : plan.harbours()) {
        if (harbour.terminal()) continue;
        for (const auto kind : {gen::BoatKind::Motor, gen::BoatKind::Sail})
            slots_.push_back({kind, rng::hash(plan.seed(), 0xB047D, int(kind)), slip(harbour, kind), harbour.sea, {}});
    }
}

bool Boats::enter(glm::vec3 feet, float seconds) {
    if (driven_) return false;
    Slot* best = nullptr;
    double reach = 4.65;
    for (Slot& s : slots_) {
        const auto p = s.body ? s.body->position() : glm::vec3(float(s.at.x), s.grounded ? float(s.grounded->origin.y) : height(s.at, seconds), float(s.at.y));
        const double distance = glm::distance(glm::dvec2(p.x, p.z), glm::dvec2(feet.x, feet.z));
        if (distance < reach && std::abs(feet.y - (p.y + gen::boatSize(s.kind).deck)) < 1.65f &&
            (!s.body || glm::length(s.body->velocity()) < 2.0f)) {
            best = &s;
            reach = distance;
        }
    }
    if (!best) return false;
    if (!best->body) {
        const auto p = best->at;
        const float y = best->grounded ? float(best->grounded->origin.y) : height(p, seconds);
        best->body = std::make_unique<phys::Boat>(world_, best->kind,
            glm::vec3(float(p.x), y, float(p.y)), float(std::atan2(best->heading.x, best->heading.y)));
    }
    driven_ = best->body.get();
    return true;
}

std::optional<glm::vec3> Boats::leave() {
    if (!driven_ || glm::length(driven_->velocity()) > 2.1f) return {};
    const auto p = driven_->position(), f = driven_->forward();
    const glm::vec3 right(f.z, 0, -f.x);
    float best = 30.0f;
    std::optional<glm::vec3> exit;
    for (float lateral : {-3.6f, -2.0f, 2.0f, 3.6f})
        for (float longitudinal : {-2.65f, 0.0f, 2.65f}) {
            auto reach = p + right * lateral + glm::vec3(f.x, 0, f.z) * longitudinal;
            const float floor = world_.groundBelow(reach.x, reach.z, p.y + 2.6f, 0.15f);
            if (floor <= 0.15f) continue;
            reach.y = floor + 0.06f;
            const float distance = glm::distance(p, reach);
            if (distance < best) best = distance, exit = reach;
        }
    if (exit) driven_ = nullptr;
    return exit;
}

void Boats::parkBeyond(glm::dvec2 focus, float seconds) {
    for (Slot& s : slots_) {
        if (!s.body || s.body.get() == driven_) continue;
        const auto p = s.body->position();
        const glm::dvec2 at(p.x, p.z);
        if (glm::distance(at, focus) < 225.0) continue;
        s.at = at;
        const auto f = s.body->forward();
        const glm::dvec2 forward(f.x, f.z);
        if (glm::dot(forward, forward) > 1e-6) s.heading = glm::normalize(forward);
        const float draft = gen::boatSize(s.kind).draft * 0.79f;
        s.grounded.reset();
        if (plan_.island().ground(at) + draft >= height(at, seconds) - 0.04f) {
            const auto body = s.body->body(1.0f);
            s.grounded = BoatDraw{s.kind, s.seed, glm::dvec3(p), glm::mat4(glm::mat3(body)), s.body->sailAngle()};
        }
        s.body.reset();
    }
}

void Boats::step(const phys::DriveInput& in, float seconds) {
    for (const Slot& s : slots_)
        if (s.body) s.body->step(s.body.get() == driven_ ? in : phys::DriveInput{.brake = true}, seconds);
}

void Boats::afterStep(float seconds) {
    for (const Slot& s : slots_)
        if (s.body) s.body->afterStep();
    std::erase_if(wake_, [seconds](const BoatWake& w) { return seconds - w.seconds >= 5.0f; });
    if (!driven_) return;
    const auto p = driven_->position(), f = driven_->forward(), v = driven_->velocity();
    const glm::vec2 flat(f.x, f.z);
    if (glm::dot(flat, flat) < 1e-6f) return;
    const glm::vec2 along = glm::normalize(flat);
    const glm::dvec2 stern = glm::dvec2(p.x, p.z) - glm::dvec2(along) * (0.44 * gen::boatSize(driven_->kind()).length);
    const float speed = glm::length(glm::vec2(v.x, v.z));
    if (speed < 1.3f || (!wake_.empty() && glm::distance(wake_.back().position, stern) < 2.8)) return;
    if (wake_.size() == kWakeSamples) wake_.erase(wake_.begin());
    wake_.push_back({stern, along, seconds, glm::clamp(speed / 10.0f, 0.0f, 1.0f)});
}

void Boats::draws(glm::dvec3 eye, float alpha, float seconds, std::vector<BoatDraw>& out) const {
    for (const Slot& s : slots_) {
        if (!s.body) {
            if (glm::distance(glm::dvec2(eye.x, eye.z), s.at) < 1400.0)
                out.push_back(s.grounded ? *s.grounded : boatAt(s.kind, s.seed, s.at, s.heading, seconds));
            continue;
        }
        const glm::mat4 m = s.body->body(alpha);
        if (glm::distance(eye, glm::dvec3(m[3])) < 1400.0)
            out.push_back({s.kind, s.seed, glm::dvec3(m[3]), glm::mat4(glm::mat3(m)), s.body->sailAngle()});
    }
}

}  // namespace sea
