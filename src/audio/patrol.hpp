#pragma once

#include "audio/mixer.hpp"
#include "police/signals.hpp"
#include "rng.hpp"

#include <cmath>

namespace audio {

class Siren final : public Source {
    static constexpr float tau=6.28318530718f;
    float phase_=0.f, sweep_=0.f;
    float period_;
public:
    explicit Siren(bool bike):period_(bike ? .44f : 2.85f) {}
    void render(float* out,int n) override {
        for (int i=0;i<n;++i) {
            const float ramp=1.f-std::abs(2.f*sweep_-1.f);
            const float frequency=615.f+770.f*ramp*(1.55f-.55f*ramp);
            phase_+=frequency*tau/kRate;
            if (phase_>=tau) phase_-=tau;
            sweep_+=1.f/(period_*kRate);
            if (sweep_>=1.f) sweep_-=1.f;
            const float s=std::sin(phase_);
            out[i]=s*(.47f-.26f*s*s)+.042f*std::sin(phase_*2.f);
        }
    }
};

class Rotor final : public Source {
    Rng noise_;
    float phase_=0.f, wash_=0.f;
public:
    explicit Rotor(std::uint64_t id):noise_(id) {}
    void render(float* out,int n) override {
        for (int i=0;i<n;++i) {
            phase_+=19.7f*6.28318530718f/kRate;
            if (phase_>=6.28318530718f) phase_-=6.28318530718f;
            wash_+=.062f*(noise_.uniform(-1.f,1.f)-wash_);
            const float beat=.5f+.5f*std::cos(phase_);
            const float pulse=beat*beat*beat;
            out[i]=(.44f+.56f*pulse)*(.21f*std::sin(phase_*4.f)+.09f*std::sin(phase_*7.f))
                   +(.15f+.61f*pulse)*wash_;
        }
    }
};

class PatrolMix {
    struct Channel {
        int voice=0;
        std::uint64_t id=0;
    };
    std::array<Channel,2> channels_{};
public:
    void update(Mixer& mixer,const police::Signals& signals) {
        for (unsigned i=0;i<channels_.size();++i) {
            auto& c=channels_[i];
            const auto& s=signals[i];
            if (c.voice && (!s.gain || c.id!=s.id)) {
                mixer.stop(c.voice);
                c={};
            }
            if (!s.gain) continue;
            if (!c.voice || !mixer.playing(c.voice)) {
                c.id=s.id;
                c.voice=i ? mixer.play(std::make_unique<Rotor>(s.id),s.at,s.gain,700.f,36.f)
                          : mixer.play(std::make_unique<Siren>(s.rapid),s.at,s.gain,380.f,12.f);
            }
            mixer.setGain(c.voice,s.gain);
            mixer.move(c.voice,s.at);
        }
    }
};

}
