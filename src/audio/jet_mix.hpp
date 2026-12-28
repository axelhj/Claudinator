#pragma once

#include "audio/effects.hpp"
#include "audio/mixer.hpp"

#include <algorithm>
#include <cmath>

namespace audio {

// This voice only follows engine power. Keep the jet's original speed
// response, airframe buffet and ambient wind on their original channels.
class FighterExhaust final : public Source {
public:
    explicit FighterExhaust(std::uint64_t seed) : noise_(rng::hash(seed,0xC04E)) {}
    void set(float throttle) { demand_=throttle; }
    void render(float* out,int n) override {
        constexpr double turn=6.283185307179586;
        for (int i=0; i<n; ++i) {
            spool_+=(demand_-spool_)*(3.4f/kRate);
            const float sample=noise_.uniform(-1.f,1.f);
            const float gas=sample-sub_(sample,35.f);
            const float pulse=std::clamp(38.f*surge_(sample,3.8f),-.65f,.65f);
            const float rumble=rumble_(gas,115.f+65.f*spool_);
            const float exhaust=exhaust_(gas,740.f+510.f*spool_);
            const float core=body_(exhaust+2.85f*rumble,1500.f);
            phase_+=turn*(72.+96.*spool_+12.*pulse)/kRate;
            if (phase_>=turn) phase_-=turn;
            const float shaft=float(std::sin(phase_)+.32*std::sin(3.*phase_));
            const float rasp=rasp_(exhaust-rumble,1250.f)*(.78f+.56f*shaft);
            const float motor=(.72f+.62f*spool_)*(core+rasp)*(1.f+.18f*pulse);
            // Compress only the exhaust peaks before they meet the other
            // voices, preserving the rise in level as the turbines spool up.
            out[i]=motor/std::sqrt(1.f+2.8f*motor*motor);
        }
    }
private:
    Rng noise_;
    LowPass sub_, surge_, rumble_, exhaust_, body_, rasp_;
    float demand_=0, spool_=0;
    double phase_=0;
};

inline int startExhaust(Mixer& mixer, std::uint64_t seed, glm::dvec3 at) {
    // Full power near the apron and cockpit, a modest reduction at the
    // 25 m chase camera, then normal distance attenuation on flybys.
    return mixer.play(std::make_unique<FighterExhaust>(seed),at,1.65f,850.f,20.f);
}

}
