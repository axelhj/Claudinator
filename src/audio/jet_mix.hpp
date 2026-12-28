#pragma once

#include "audio/effects.hpp"
#include "audio/mixer.hpp"

namespace audio {

inline int startJet(Mixer& mixer, std::uint64_t seed, glm::dvec3 at, bool fighter) {
    // The chase camera sits 24 m behind the pilot. Keep the fighter audible
    // there, then let it recede naturally from a stationary flyby camera.
    return mixer.play(std::make_unique<JetEngine>(seed, fighter), at,
                      fighter ? 1.f : 1.25f, 850.f, fighter ? 20.f : Mixer::kNear);
}

inline float windGain(float speedKph, bool fighter) {
    // The fighter already synthesizes speed-dependent airframe buffet.
    return 1.f + (fighter ? .35f : 2.5f) * glm::smoothstep(1000.f, 1250.f, speedKph);
}

}
