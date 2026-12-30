#pragma once

#include <cmath>
#include <cstdint>

namespace phys {

// A reverse manoeuvre starts at rest. A spin starts forwards, crosses
// broadside and only then rolls tail first. Change only the wheel request
// for a new key press in that last phase. Never flip a held key as the
// car rotates past the side of the slide.
class SkidKeys {
    enum class Phase : std::uint8_t { Idle, Forward, Broadside, Held, Backwards };
    Phase phase_=Phase::Idle;
    std::int8_t last_=0;

public:
    float update(float key,float forward,float lateral,bool reverse) {
        const float side=std::abs(lateral);
        const auto pressed=std::int8_t((key>0.f)-(key<0.f));
        const bool held=pressed && pressed==last_;
        last_=pressed;
        if (reverse || forward*forward+side*side<4.f) phase_=Phase::Idle;
        else if (forward>=5.f && forward>=side) phase_=Phase::Forward;
        else if (phase_==Phase::Forward && side>=4.f && side>std::abs(forward)) phase_=Phase::Broadside;
        else if (phase_==Phase::Forward && forward<=0.f) phase_=Phase::Idle;
        else if (phase_==Phase::Broadside && forward< -2.f && -forward>.5f*side)
            phase_=held ? Phase::Held : Phase::Backwards;
        else if (phase_==Phase::Held || phase_==Phase::Backwards) {
            if (forward>=0.f) phase_=Phase::Idle;
            else if (!held) phase_=Phase::Backwards;
        }
        return phase_==Phase::Backwards ? -key : key;
    }
};

} // namespace phys
