// Smoke and fire (pure): particles from sources (a wrecked car's engine), each rising, slowing
// and drifting with the wind. Smoke puffs grow and thin out over a few seconds; flames are
// short, bright and shrinking. Drawn by ParticlePass (camera-facing soft quads). Emission is
// by rate with a carried fraction, so it does not depend on the frame rate; randomness from Rng.
#pragma once

#include "rng.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace fx {

enum class Kind : std::uint8_t { Smoke, Fire, Impact };

struct Particle {
    glm::dvec3 pos{0.0};
    glm::vec3 vel{0.0f};
    float age = 0.0f, life = 1.0f;
    float size = 0.5f, grow = 0.0f;  // m across now, m/s
    float shade = 1.0f;              // smoke: how dark (0 black .. 1 grey); fire: how hot
    Kind kind = Kind::Smoke;
    float fade() const { return age / life; }  // 0 .. 1
};

// A place giving off smoke and fire, each 0 (none) .. 1 (thick, blazing).
struct Source {
    glm::dvec3 at{0.0};
    glm::vec3 vel{0.0f};  // its own (a moving car's)
    float smoke = 0.0f, fire = 0.0f;
};

class Particles {
public:
    static constexpr std::size_t kMax = 2000;
    static constexpr float kSmokeRate = 22.0f, kFireRate = 45.0f;  // per s at 1

    explicit Particles(std::uint64_t seed = 1) : rng_(seed) {}
    // Emits from the sources for dt, then moves and ages everything (wind: m/s, xz).
    void update(const std::vector<Source>& sources, glm::vec2 wind, float dt);
    // An explosion at `at`: a short flash, a fireball flung out and up, and black smoke.
    void burst(glm::dvec3 at);
    void impact(glm::dvec3 at, glm::vec3 dir);
    void stream(glm::dvec3 at, glm::vec3 dir, float reach);
    const std::vector<Particle>& all() const { return p_; }
    void clear() { p_.clear(), carry_.clear(); }

private:
    void spawn(const Source& s, Kind k);
    Rng rng_;
    std::vector<Particle> p_;
    std::vector<float> carry_;  // per source and kind: the fraction of a particle owed
};

}  // namespace fx
