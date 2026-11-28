// The ambience (pure, no SDL): four endless voices in the listener's head whose levels follow
// where the listener is (ambienceLevels).
// - Wind: low-passed noise whose cutoff and level drift in gusts; stronger higher up and in
//   open country.
// - Surf: waves every 6-10 s, a swell, a bright break and a long wash; near the shore.
// - Birds: songs of 3-8 chirps (fast sweeps with a trill) between pauses; in the countryside,
//   fewer in town.
// - Hum: distant traffic, a rumble of brown noise and slow beating low tones; downtown.
// Each level glides, so walking from one place to another blends them. At level 1 each is a
// background: RMS about 0.04-0.1, peaks under 0.6 (tested).
#pragma once

#include "audio/effects.hpp"
#include "plan.hpp"

#include <glm/glm.hpp>

namespace audio {

struct AmbienceLevels {
    float wind = 0.0f, surf = 0.0f, birds = 0.0f, hum = 0.0f;  // each 0..1
};
AmbienceLevels ambienceLevels(const town::Plan& plan, glm::vec3 listener);

// The base of the four: a level that glides to its target.
class Ambient : public Source {
public:
    void set(float level) { target_ = level; }

protected:
    explicit Ambient(std::uint64_t seed) : noise_(seed) {}
    float level() {  // per sample
        level_ += (target_ - level_) * 0.00005f;
        return level_;
    }
    float noise() { return noise_.uniform(-1.0f, 1.0f); }
    Rng noise_;

private:
    float target_ = 0.0f, level_ = 0.0f;
};

class Wind : public Ambient {
public:
    explicit Wind(std::uint64_t seed) : Ambient(rng::hash(seed, 0x3170)) {}
    void render(float* out, int n) override;

private:
    float gust_ = 0.5f, gustTarget_ = 0.5f;
    int untilGust_ = 0;
    LowPass a_, b_;
};

class Surf : public Ambient {
public:
    explicit Surf(std::uint64_t seed) : Ambient(rng::hash(seed, 0x5F2F)) {}
    void render(float* out, int n) override;

private:
    double t_ = 0.0, next_ = 0.0, wave_ = -100.0;  // seconds; the current wave's start
    float size_ = 1.0f;
    LowPass a_, b_;
};

class Birds : public Ambient {
public:
    explicit Birds(std::uint64_t seed) : Ambient(rng::hash(seed, 0xB12D)) {}
    void render(float* out, int n) override;

private:
    struct Chirp {
        double at;
        float length, from, to, trill;
    };
    void song(double from);
    double t_ = 0.0, next_ = 0.5;
    std::vector<Chirp> chirps_;
    double phase_ = 0.0;
};

class Hum : public Ambient {
public:
    explicit Hum(std::uint64_t seed) : Ambient(rng::hash(seed, 0x4A11)) {}
    void render(float* out, int n) override;

private:
    double t_ = 0.0;
    float brown_ = 0.0f;
    LowPass a_;
};

}  // namespace audio
