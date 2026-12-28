#include "fx/particles.hpp"

#include <algorithm>
#include <cmath>

namespace fx {

void Particles::spawn(const Source& s, Kind k) {
    if (p_.size() >= kMax) return;
    Particle p;
    p.kind = k;
    const glm::vec3 jitter(rng_.uniform(-1.0f, 1.0f), rng_.uniform(-1.0f, 1.0f), rng_.uniform(-1.0f, 1.0f));
    p.phase=31.f*jitter.x+13.f*jitter.z;
    p.pos = s.at + glm::dvec3(jitter * 0.25f);
    if (k == Kind::Smoke) {
        p.vel = s.vel * 0.5f + glm::vec3(jitter.x * 0.4f, 1.6f + 0.6f * rng_.uniform(0.0f, 1.0f), jitter.z * 0.4f);
        p.life = rng_.uniform(3.5f, 6.0f);
        p.size = rng_.uniform(0.5f, 0.8f);
        p.grow = rng_.uniform(0.5f, 0.8f);
        p.shade = std::clamp(0.7f - 0.7f * s.fire + rng_.uniform(-0.1f, 0.1f), 0.0f, 1.0f);                      
    } else {
        p.vel = s.vel * 0.8f + glm::vec3(jitter.x * 0.5f, 2.2f + rng_.uniform(0.0f, 1.2f), jitter.z * 0.5f);
        p.life = rng_.uniform(0.45f, 0.9f);
        p.size = rng_.uniform(0.6f, 1.0f);
        p.grow = -0.6f;
        p.shade = rng_.uniform(0.7f, 1.0f);
    }
    p_.push_back(p);
}

void Particles::burst(glm::dvec3 at) {
    const auto add = [&](Kind k, float speed, float up, float size, float grow, float life, float shade) {
        if (p_.size() >= kMax) return;
        glm::vec3 d(rng_.uniform(-1.0f, 1.0f), rng_.uniform(0.0f, 1.0f), rng_.uniform(-1.0f, 1.0f));
        d = glm::normalize(d + glm::vec3(0.0f, 0.3f, 0.0f));
        Particle p;
        p.kind = k;
        p.phase = 31.f*d.x+13.f*d.z;
        p.pos = at + glm::dvec3(d * 0.6f);
        p.vel = d * speed * rng_.uniform(0.5f, 1.0f) + glm::vec3(0.0f, up, 0.0f);
        p.size = size * rng_.uniform(0.7f, 1.2f);
        p.grow = grow;
        p.life = life * rng_.uniform(0.7f, 1.3f);
        p.shade = shade;
        p_.push_back(p);
    };
    for (int i = 0; i < 4; ++i) add(Kind::Fire, 1.5f, 0.0f, 6.0f, 3.0f, 0.2f, 0.45f);               
    for (int i = 0; i < 50; ++i) add(Kind::Fire, 7.0f, 3.0f, 2.0f, 1.0f, 1.0f, 0.45f);                 
    for (int i = 0; i < 40; ++i) add(Kind::Smoke, 6.0f, 2.5f, 2.0f, 1.4f, 7.0f, 0.12f);               
}

void Particles::flameJet(glm::dvec3 at, glm::vec3 dir, float reach) {
    // Overlap expanding volumes along the central ray. Fewer samples are
    // needed at the wide end, where their footprints already overlap.
    for (float d=.04f; d<reach && p_.size()<kMax;) {
        const float span=.39f+.19f*d;
        const glm::vec3 swirl(rng_.uniform(-1,1),rng_.uniform(-.3f,1.f),rng_.uniform(-1,1));
        const auto drift=swirl*(span*.095f);
        const float life=.15f+.014f*d;
        const float speed=std::min(5.f,(reach-d)/life);
        p_.push_back({at+glm::dvec3(dir*d+drift),dir*speed+swirl*(.4f+.05f*d),0.f,
                      life,span,span*1.35f,1.f-.028f*d,Kind::Jet,rng_.uniform(0,6.28f)});
        d+=span*.46f;
    }
}

void Particles::stream(glm::dvec3 at, glm::vec3 dir, float reach) {
    for (int i = 0; i < 8 && p_.size() < kMax; ++i) {
        const float offset = reach * rng_.uniform(0.0f, 1.0f);
        const glm::vec3 drift(rng_.uniform(-.3f, .3f), rng_.uniform(-.2f, .3f), rng_.uniform(-.3f, .3f));
        p_.push_back({at + glm::dvec3(dir * offset + drift), 2.5f * dir + drift, 0.0f,
                      rng_.uniform(.17f, .4f), .22f + .07f * offset, .8f, .75f, Kind::Fire});
    }
}

void Particles::shatter(glm::dvec3 at, glm::vec3 dir) {
    for (int i=0; i<14 && p_.size()<kMax; ++i) {
        const glm::vec3 scatter(rng_.uniform(-1.f,1.f),rng_.uniform(-.7f,1.9f),rng_.uniform(-1.f,1.f));
        p_.push_back({at,scatter+dir*rng_.uniform(-.6f,1.8f),0.f,rng_.uniform(.28f,.58f),
                      rng_.uniform(.045f,.115f),0.f,rng_.uniform(.52f,1.f),Kind::Glass});
    }
}

void Particles::impact(glm::dvec3 at, glm::vec3 dir) {
    for (int i = 0; i < 10 && p_.size() < kMax; ++i) {
        const glm::vec3 spray(rng_.uniform(-1.3f, 1.3f), rng_.uniform(-.2f, 1.7f), rng_.uniform(-1.3f, 1.3f));
        p_.push_back({at - glm::dvec3(dir * .035f), spray - dir * rng_.uniform(.5f, 2.3f), 0.0f,
                      rng_.uniform(.2f, .43f), rng_.uniform(.04f, .09f), -.02f,
                      rng_.uniform(.55f, 1.0f), Kind::Impact});
    }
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
        if (p.kind == Kind::Impact || p.kind == Kind::Glass) {
            p.vel.y -= 9.8f * dt;
            p.pos += glm::dvec3(p.vel * dt);
            p.size = std::max(p.size + p.grow * dt, .02f);
            continue;
        }
                                                                                      
        const float drag = p.kind == Kind::Smoke ? 0.8f : 0.4f, lift = p.kind == Kind::Smoke ? 0.35f : p.kind == Kind::Jet ? 8.f : 1.5f;
        p.vel += (w - p.vel) * std::min(drag * dt, 1.0f) * glm::vec3(1.0f, 0.5f, 1.0f) + glm::vec3(0.0f, lift * dt, 0.0f);
        p.pos += glm::dvec3(p.vel * dt);
        p.size = std::max(p.size + p.grow * dt, 0.05f);
    }
    std::erase_if(p_, [](const Particle& p) { return p.age >= p.life; });
}

}                 
