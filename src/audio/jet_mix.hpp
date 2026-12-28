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

// The inlet is audible in the cabin and on the apron. The two shafts respond
// at different rates and wander slightly, keeping their pitch from locking.
class Turbine final : public Source {
public:
    explicit Turbine(std::uint64_t seed) : noise_(rng::hash(seed,0xF41A)) {}
    void set(float throttle) { demand_ = std::clamp(throttle,0.f,1.f); }

    void render(float* out,int n) override {
        for (int i = 0; i < n; ++i) {
            fan_ += (demand_-fan_)*(2.6f/kRate);
            core_ += (demand_-core_)*(4.7f/kRate);
            fade_ += (1.f-fade_)*(28.f/kRate);
            const float a = noise_.uniform(-1.f,1.f);
            const float b = noise_.uniform(-1.f,1.f);
            const float drift = std::clamp(28.f*slow_(a,11.f),-.8f,.8f);
            const float flutter = std::clamp(15.f*fast_(b,48.f),-.8f,.8f);
            const float low = spin(lowPhase_,545.f+417.f*fan_+19.f*drift+13.f*flutter);
            const float high = spin(highPhase_,783.f+394.f*core_+19.f*flutter-16.f*drift);
            const float tone = low*(1.f+.29f*flutter)+high*(.43f-.22f*drift);
            out[i] = fade_*(.014f+.009f*fan_)*tone;
        }
    }

private:
    static float spin(double& phase,float hz) {
        constexpr double turn = 6.283185307179586;
        phase += turn*hz/kRate;
        if (phase >= turn) phase -= turn;
        return float(std::sin(phase));
    }
    Rng noise_;
    LowPass slow_,fast_;
    double lowPhase_ = 0., highPhase_ = 0.;
    float demand_ = 0, fan_ = 0, core_ = 0, fade_ = 0;
};

inline int startTurbine(Mixer& mixer, std::uint64_t seed, glm::dvec3 at, bool fighter) {
    return mixer.play(std::make_unique<Turbine>(seed),at,fighter ? 1.f : .53f,29.f,7.f);
}

// Keep the original engine and exhaust independent of the inlet's distance
// cutoff. A ground listener hears the engine without the pilot's speed buffet.
class JetMix {
public:
    static constexpr float reach = 850.f;

    bool running(const Mixer& mixer,bool fighter) const {
        return mixer.playing(engine_) && mixer.playing(inlet_) && mixer.playing(exhaust_) == fighter;
    }
    void stop(Mixer& mixer) {
        for (int* id : {&engine_,&exhaust_,&inlet_})
            if (*id) mixer.stop(*id), *id = 0;
    }
    void start(Mixer& mixer,std::uint64_t key,glm::dvec3 at,bool fighter) {
        stop(mixer);
        engine_ = mixer.play(std::make_unique<JetEngine>(key,fighter),at,1.25f,reach);
        if (fighter) exhaust_ = startExhaust(mixer,key,at);
        inlet_ = startTurbine(mixer,key,at,fighter);
    }
    void follow(Mixer& mixer,glm::dvec3 at,float throttle,float pilotKph = 0.f,bool fighterCabin=false) const {
        if (exhaust_) mixer.setGain(inlet_,fighterCabin ? 2.35f : 1.f);
        for (int id : {engine_,exhaust_,inlet_}) if (id) mixer.move(id,at);
        if (auto* engine = static_cast<JetEngine*>(mixer.source(engine_))) engine->set(throttle,pilotKph);
        if (auto* motor = static_cast<FighterExhaust*>(mixer.source(exhaust_))) motor->set(throttle);
        if (auto* intake = static_cast<Turbine*>(mixer.source(inlet_))) intake->set(throttle);
    }

private:
    int engine_ = 0, exhaust_ = 0, inlet_ = 0;
};

}
