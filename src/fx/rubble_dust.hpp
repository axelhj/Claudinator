#pragma once

#include "fx/particles.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace fx::rubble {

// Reuse ordinary impact puffs for the slower ground-hugging surge. A single
// bay, a roof caving in, or repeated hits on one point should stay local.
// At most two overlapping block-sized clouds contribute large screen quads.
inline constexpr int kLobes = 48, kMaxBroad = 2 * kLobes;

// Shade carries optical density to particle.vert/frag. The dense layer is
// above 1.5, while the short-lived grit at the impact stays below 1.2.
inline bool broad(const Particle& p) { return p.kind == Kind::Dust && p.shade > 1.5f; }

inline void raise(std::vector<Particle>& particles) {
    std::array<glm::dvec3,6> sites{};
    int count = 0, live = 0;
    for (const auto& p : particles) {
        if (p.kind != Kind::Dust) continue;
        if (broad(p)) { ++live; continue; }
        if (p.age > 0.f || count == int(sites.size())) continue;
        int i = 0;
        while (i < count && glm::distance(sites[i],p.pos) > 40.) ++i;
        if (i == count) sites[count++] = p.pos;
    }
    for (int k = 0; k < count && live + kLobes <= kMaxBroad; ++k) {
        std::array<Particle*,kLobes> picked{};
        glm::dvec3 centre{};
        double span = 0.;
        float strength = 0.f;
        int n = 0;
        // A deck lands in several waves. Collect the last second of
        // landings around each new impact, keeping the newest particles.
        for (auto it = particles.rbegin(); it != particles.rend(); ++it) {
            auto& p = *it;
            if (p.kind != Kind::Dust || std::abs(p.surface-sites[k].y) > 4.) continue;
            const double distance = glm::distance(p.pos,sites[k]);
            if (distance > 40.) continue;
            if (broad(p)) {
                if (p.fade() < .42f) { n = 0; break; }
                continue;
            }
            if (p.age > 1.25f) continue;
            span = std::max(span,distance);
            centre += glm::dvec3(p.pos.x,p.surface,p.pos.z);
            strength += p.grow;
            if (n < kLobes) picked[n] = &p;
            ++n;
        }
        if (n < kLobes || span < 6. || strength < 1.4f*n) continue;
        centre /= double(n);
        live += kLobes;
        const float turn = picked[0]->phase;
        Rng rng(rng::hash(0xD057,int(centre.x),int(centre.z),int(turn*1000.f)));
        for (int i = 0; i < kLobes; ++i) {
            // Equal-area spiral. The rim runs ahead while successive,
            // slower billows fill the wake and linger around the rubble.
            const float a = turn + i*2.399963f + rng.uniform(-.07f,.07f);
            const glm::vec3 out(std::cos(a),0,std::sin(a));
            const float r = std::sqrt((i+.4f)/kLobes);
            const auto v = out * (r*rng.uniform(18.9f,21.6f));
            const auto start = centre + glm::dvec3(out*(r*3.5f)) + glm::dvec3(0,.36,0);
            *picked[i] = {start,v,0.f,rng.uniform(16.f,23.f),3.6f,rng.uniform(22.f,31.f),
                          rng.uniform(1.76f,2.4f),Kind::Dust,rng.uniform(0.f,6.28f),centre.y};
        }
    }
}

inline void roll(Particle& p, glm::vec3 wind, float dt) {
    // Integrate exponential drag exactly. The leading edge travels about
    // 50 m before wind takes over, regardless of the simulation timestep.
    constexpr float drag = .40f;
    const auto drift = wind*.29f;
    const auto relative = p.vel - drift;
    const float decay = std::exp(-drag*dt);
    p.pos += glm::dvec3(drift*dt + relative*((1.f-decay)/drag));
    p.vel = drift + relative*decay;
    const float settling = glm::smoothstep(.42f,1.f,p.fade());
    const float swell = 1.f-std::exp(-.67f*p.age);
    const float rise = 2.45f + .46f*std::sin(p.phase+p.age*.84f);
    p.pos.y = p.surface+.36 + rise*swell*(1.f-.8f*settling);
    p.size = 3.6f+p.grow*swell;
}

} // namespace fx::rubble
