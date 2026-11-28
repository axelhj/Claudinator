#include "fx/particles.hpp"

#include <algorithm>
#include <cmath>

namespace fx {

void Particles::spawn(const Source& s, Kind k) {
    if (p_.size() >= kMax) return;
    Particle p;
    p.kind = k;
    const glm::vec3 jitter(rng_.uniform(-1.0f, 1.0f), rng_.uniform(-1.0f, 1.0f), rng_.uniform(-1.0f, 1.0f));
    p.pos = s.at + glm::dvec3(jitter * 0.25f);
    if (k == Kind::Smoke) {
        p.vel = s.vel * 0.5f + glm::vec3(jitter.x * 0.4f, 1.6f + 0.6f * rng_.uniform(0.0f, 1.0f), jitter.z * 0.4f);
        p.life = rng_.uniform(3.5f, 6.0f);
        p.size = rng_.uniform(0.5f, 0.8f);
        p.grow = rng_.uniform(0.5f, 0.8f);
        p.shade = std::clamp(0.7f - 0.5f * s.fire + rng_.uniform(-0.1f, 0.1f), 0.1f, 1.0f);  // blacker over a fire
    } else {
        p.vel = s.vel * 0.8f + glm::vec3(jitter.x * 0.5f, 2.2f + rng_.uniform(0.0f, 1.2f), jitter.z * 0.5f);
        p.life = rng_.uniform(0.45f, 0.9f);
        p.size = rng_.uniform(0.6f, 1.0f);
        p.grow = -0.6f;
        p.shade = rng_.uniform(0.7f, 1.0f);
    }
    p_.push_back(p);
}

void Particles::update(const std::vector<Source>& sources, glm::vec2 wind, float dt) {
    if (dt <= 0.0f) return;
    carry_.resize(sources.size() * 2, 0.0f);
    for (std::size_t i = 0; i < sources.size(); ++i)
        for (const Kind k : {Kind::Smoke, Kind::Fire}) {
            const float rate = k == Kind::Smoke ? sources[i].smoke * kSmokeRate : sources[i].fire * kFireRate;
            float& owed = carry_[i * 2 + (k == Kind::Fire)];
            owed += rate * dt;
            for (; owed >= 1.0f; owed -= 1.0f) spawn(sources[i], k);
        }
    const glm::vec3 w(wind.x, 0.0f, wind.y);
    for (Particle& p : p_) {
        p.age += dt;
        // Drag towards the wind (smoke more), lifting a little (buoyancy, fire more).
        const float drag = p.kind == Kind::Smoke ? 0.8f : 0.4f, lift = p.kind == Kind::Smoke ? 0.35f : 1.5f;
        p.vel += (w - p.vel) * std::min(drag * dt, 1.0f) * glm::vec3(1.0f, 0.5f, 1.0f) + glm::vec3(0.0f, lift * dt, 0.0f);
        p.pos += glm::dvec3(p.vel * dt);
        p.size = std::max(p.size + p.grow * dt, 0.05f);
    }
    std::erase_if(p_, [](const Particle& p) { return p.age >= p.life; });
}

}  // namespace fx
