// Sound effects (pure, no SDL), synthesized from noise, sines and one-pole filters; each
// follows from its seed. One-shots: a gunshot (crack, boom, tail), a crash thump (a low burst
// with a metal clank, by strength), a footstep (a padded heel's low thud and a soft scuff), a
// knock (a short hard tick: a fence panel hit). Continuous: an engine (firing pulses at the
// revs with a low rumble, brighter and louder under load), a tyre squeal (a wobbling tone in
// hiss, by slip).
#pragma once

#include "audio/source.hpp"
#include "rng.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

namespace audio {

// A one-pole low-pass, cutoff in Hz.
struct LowPass {
    float y = 0.0f;
    float operator()(float x, float hz) {
        const float a = 1.0f - std::exp(-6.2831853f * hz / float(kRate));
        return y += a * (x - y);
    }
};

// A one-shot: a sum of parts, each an envelope over time; done after `length` seconds.
class OneShot : public Source {
public:
    void render(float* out, int n) override;
    bool done() const override { return t_ >= length_; }

protected:
    explicit OneShot(std::uint64_t seed, float length) : noise_(seed), length_(length) {}
    virtual float sample(float t) = 0;  // t: seconds since the start
    float noise() { return noise_.uniform(-1.0f, 1.0f); }

private:
    Rng noise_;
    float length_;
    double t_ = 0.0;
};

class Gunshot : public OneShot {
public:
    explicit Gunshot(std::uint64_t seed, float pitch = 1.0f);

private:
    float sample(float t) override;
    float pitch_;
    LowPass boom_, tail_;
    double phase_ = 0.0;
};

class FlameJet : public OneShot {
public:
    explicit FlameJet(std::uint64_t seed);
private:
    float sample(float t) override;
    LowPass upper_, lower_, flutter_;
};

class Thump : public OneShot {
public:
    Thump(std::uint64_t seed, float strength);  // strength 0..1

private:
    float sample(float t) override;
    float strength_;
    float ring_[3];  // the clank's partials (Hz)
    LowPass low_;
};

// An explosion: a crack, a deep boom sweeping down and a long rumbling tail.
class Blast : public OneShot {
public:
    explicit Blast(std::uint64_t seed);

private:
    float sample(float t) override;
    LowPass boom_, boom2_, tail_;
    double phase_ = 0.0;
};

class Step : public OneShot {
public:
    Step(std::uint64_t seed, float weight);  // weight: 0 a walk, 1 a run, more a landing

private:
    float sample(float t) override;
    float gain_, heel_, scuffAt_;
    double phase_ = 0.0;
    LowPass low_, low2_, hiss_, hissLow_;
};

class Knock : public OneShot {
public:
    explicit Knock(std::uint64_t seed);

private:
    float sample(float t) override;
    float gain_, cutoff_;
    LowPass low_, low2_;
};

class Engine : public Source {
public:
    explicit Engine(std::uint64_t seed);
    // rpm (idle about 800), load 0..1 (the throttle); both glide.
    void set(float rpm, float load) { rpm_ = rpm, load_ = load; }
    void render(float* out, int n) override;

private:
    Rng noise_;
    float rpm_ = 800.0f, load_ = 0.0f, rpmNow_ = 800.0f, loadNow_ = 0.0f;
    double phase_ = 0.0;
    float detune_;
    LowPass low_;
};

class Squeal : public Source {
public:
    explicit Squeal(std::uint64_t seed);
    void set(float slip) { slip_ = slip; }  // 0..1; glides
    void render(float* out, int n) override;

private:
    Rng noise_;
    float slip_ = 0.0f, level_ = 0.0f, hz_;
    double phase_ = 0.0, wobble_ = 0.0;
    LowPass a_, b_;
};

// A passing train: low rolling noise rising with speed, the rail joints' soft beat and a faint
// motor whine; a hum when standing.
class Rumble : public Source {
public:
    explicit Rumble(std::uint64_t seed);
    void set(float speed) { speed_ = speed; }  // m/s; glides
    void render(float* out, int n) override;

private:
    Rng noise_;
    float speed_ = 0.0f, v_ = 0.0f;
    double whine_ = 0.0, beat_ = 0.0;
    LowPass a_, b_;
};

}  // namespace audio
