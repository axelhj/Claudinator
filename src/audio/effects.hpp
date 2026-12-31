                                                                                         
                                                                                              
                                                                                              
                                                                                            
                                                                                             
                  
#pragma once

#include "audio/source.hpp"
#include "rng.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace audio {

                                     
struct LowPass {
    float y = 0.0f;
    float operator()(float x, float hz) {
        const float a = 1.0f - std::exp(-6.2831853f * hz / float(kRate));
        return y += a * (x - y);
    }
};

                                                                                       
class OneShot : public Source {
public:
    void render(float* out, int n) override;
    bool done() const override { return t_ >= length_; }

protected:
    explicit OneShot(std::uint64_t seed, float length) : noise_(seed), length_(length) {}
    virtual float sample(float t) = 0;                               
    float noise() { return noise_.uniform(-1.0f, 1.0f); }

private:
    Rng noise_;
    float length_;
    double t_ = 0.0;
};

class BombHatch final : public OneShot {
public:
    static constexpr float kPlaybackGain = .5f;
    explicit BombHatch(std::uint64_t seed) : OneShot(seed,.36f) {}
private:
    LowPass contact_;
    float sample(float t) override;
};

class GlassBreak : public OneShot {
public:
    explicit GlassBreak(std::uint64_t seed);
private:
    struct Chip { float delay, duration, gain, rate; };
    std::array<Chip,56> chips_{};
    LowPass rumble_, dull_, hiss_;
    float sample(float t) override;
};

class Gunshot : public OneShot {
public:
    explicit Gunshot(std::uint64_t seed, float pitch = 1.0f);

private:
    float sample(float t) override;
    float pitch_;
    LowPass boom_, body_, tail_;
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
    Thump(std::uint64_t seed, float strength);                  

private:
    float sample(float t) override;
    float strength_;
    float ring_[3];                              
    LowPass low_;
};

                                                                             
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
    Step(std::uint64_t seed, float weight);                                              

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

class JetEngine final : public Source {
public:
    explicit JetEngine(std::uint64_t seed, bool fighter=false) : noise_(seed), fighter_(fighter) {}
    void set(float throttle, float kph) { demand_ = throttle; speed_ = kph; }
    void render(float* out, int n) override;

private:
    Rng noise_;
    const bool fighter_;
    LowPass rumble_, exhaust_, hiss_, low_, gust_, flutter_, buffet_, body_, canopy_;
    float demand_ = 0, speed_ = 0, spool_ = 0, rush_ = 0;
    double phase_ = 0;
};

class Engine : public Source {
public:
    explicit Engine(std::uint64_t seed);
                                                                  
    enum class Layout { Four, V8, CafeTwin, CruiserTwin, SportFour, CafeSportTwin, KartSingle, ElectricCart };
    void set(float rpm, float load, Layout layout=Layout::Four, int gear=0);
    void render(float* out, int n) override;

private:
    Rng noise_;
    Layout layout_ = Layout::Four;
    float rpm_ = 800.0f, load_ = 0.0f, rpmNow_ = 800.0f, loadNow_ = 0.0f;
    double phase_ = 0.0;
    float detune_;
    LowPass low_, throat_;
    int gear_ = 0, shift_ = 0;
    float firing_ = 1.f;
    float sportSample(double phase);
};

class Squeal : public Source {
public:
    explicit Squeal(std::uint64_t seed);
    void set(float slip) { slip_ = slip; }                 
    void render(float* out, int n) override;

private:
    Rng noise_;
    float slip_ = 0.0f, level_ = 0.0f, hz_;
    double phase_ = 0.0, wobble_ = 0.0;
    LowPass a_, b_;
};

                                                                                               
                                    
class Rumble : public Source {
public:
    explicit Rumble(std::uint64_t seed);
    void set(float speed) { speed_ = speed; }                
    void render(float* out, int n) override;

private:
    Rng noise_;
    float speed_ = 0.0f, v_ = 0.0f;
    double whine_ = 0.0, beat_ = 0.0;
    LowPass a_, b_;
};

}                    
