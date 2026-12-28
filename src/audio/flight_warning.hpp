#pragma once

#include "audio/source.hpp"
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace audio {

enum class Alert { Clear, Stall, Sink, Terrain };

struct FlightState {
    glm::dvec3 position{};
    glm::vec3 velocity{}, local{}; // World velocity and the same vector in aircraft axes.
    float takeoff=0, rotor=1, upright=1;
    bool helicopter=false, onGround=false, gearDown=false;
};

// Use the flight model's angle of attack and maximum lift. A rotorcraft
// instead risks losing support when the disc tilts or rotor RPM falls.
template<class Height>
Alert flightAlert(const FlightState& s,Height height) {
    if (s.onGround) return Alert::Clear;
    const auto p=s.position;
    const glm::dvec2 at(p.x,p.z),v(s.velocity.x,s.velocity.z);
    const double base=height(at);
    const double agl=p.y-base;
    const float sink=-s.velocity.y;
    const bool landing=s.gearDown && sink<4.8f &&
        (s.helicopter ? glm::length(v)<16. : glm::length(v)<s.takeoff*1.35);
    const double horizon=s.helicopter ? 2.25 : 3.2;
    // Never silence an uphill collision just because the gear is down.
    const int steps=std::clamp(int(glm::length(v)*horizon/28.),6,56);
    for (int i=1;i<=steps;++i) {
        const double t=horizon*i/steps;
        const double terrain=height(at+v*t);
        if ((landing && terrain<=base+2.) || (sink<=.2f && terrain<=base+.4)) continue;
        if (p.y-t*sink<=terrain+1.) return Alert::Terrain;
    }
    if (agl<2.5 && sink<3.f) return Alert::Clear;
    if (s.helicopter) {
        if (s.rotor<.81f || (s.upright<.33f && sink>3.f)) return Alert::Stall;
    } else {
        const float alpha=std::abs(std::atan2(s.local.y,s.local.z));
        if (alpha>.275f || glm::length(s.velocity)<.68f*s.takeoff) return Alert::Stall;
    }
    const float limit=s.helicopter ? 8.5f : 17.f;
    if (sink>limit || (sink>5.5f && agl<sink*7.)) return Alert::Sink;
    return Alert::Clear;
}

// Separate non-spatial cockpit voice. The cadence runs on audio samples
// so warnings stay recognizable through frame drops and pitch changes.
class FlightWarning final : public Source {
public:
    void set(Alert mode) {
        if (mode_==mode) return;
        mode_=mode;
        tick_=0;
    }
    bool done() const override { return mode_==Alert::Clear && envelope_<.00001f; }
    void render(float* out,int n) override {
        const bool terrain=mode_==Alert::Terrain;
        const bool stall=mode_==Alert::Stall;
        const int period=terrain ? kRate/5 : stall ? kRate/2 : kRate;
        const int length=terrain ? kRate/8 : stall ? kRate/4 : kRate/6;
        for (int i=0;i<n;++i) {
            const bool second=stall && tick_>=kRate/4;
            const int pos=second ? tick_-kRate/4 : tick_;
            const bool on=mode_!=Alert::Clear && pos<length-(stall ? kRate/12 : 0);
            const double hz=terrain ? 1430. : stall ? (second ? 1120. : 850.) : 645.;
            if (on) frequency_=hz;
            envelope_+=((on ? 1.f : 0.f)-envelope_)*(on ? .009f : .005f);
            phase_+=frequency_/kRate;
            phase_-=std::floor(phase_);
            out[i]=.32f*envelope_*float(std::sin(6.283185307179586*phase_));
            if (++tick_==period) tick_=0;
        }
    }
private:
    Alert mode_=Alert::Clear;
    int tick_=0;
    float envelope_=0;
    double phase_=0, frequency_=0;
};

}
