#include "audio/jet_mix.hpp"

#include <doctest.h>

#include <cmath>
#include <vector>

namespace {

double level(const std::vector<float>& signal) {
    double sum = 0;
    for (float v : signal) sum += double(v)*v;
    return std::sqrt(sum / signal.size());
}

int pitch(const std::vector<float>& mono) {
    int rising = 0;
    for (std::size_t i = 1; i < mono.size(); ++i)
        if (mono[i-1] < 0.f && mono[i] >= 0.f) ++rising;
    return int(rising * audio::kRate / mono.size());
}

std::vector<float> sampleJet(bool fighter, float throttle, float distance, bool withTurbine) {
    const glm::dvec3 centre(1700000.001, 186.23, -4300000.5);
    const auto at = centre + glm::dvec3(0,0,distance);
    audio::Mixer mixer;
    mixer.setListener({centre,{1,0,0}});
    audio::JetMix jet;
    if (withTurbine) {
        jet.start(mixer,42,at,fighter);
        jet.follow(mixer,at,throttle,1300.f);
        CHECK(jet.running(mixer,fighter));
    } else {
        const int engine = mixer.play(std::make_unique<audio::JetEngine>(42,fighter),at,1.25f,850.f);
        static_cast<audio::JetEngine*>(mixer.source(engine))->set(throttle,1300.f);
        if (fighter) {
            const int exhaust = audio::startExhaust(mixer,42,at);
            static_cast<audio::FighterExhaust*>(mixer.source(exhaust))->set(throttle);
        }
    }
    std::vector<float> out(audio::kRate * 2);
    mixer.render(out.data(),audio::kRate);
    mixer.render(out.data(),audio::kRate);
    if (withTurbine) {
        jet.stop(mixer);
        CHECK(mixer.voices() == 0);
    }
    return out;
}

}

TEST_CASE("turbine pitch follows throttle with a gentle spool up") {
    audio::Turbine turbine(42);
    std::vector<float> idle(audio::kRate), ramp(audio::kRate/8), full(audio::kRate);
    turbine.render(idle.data(),int(idle.size()));
    turbine.set(1);
    turbine.render(ramp.data(),int(ramp.size()));
    turbine.render(full.data(),int(full.size()));
    turbine.render(full.data(),int(full.size()));
    CHECK(pitch(idle) > 480);
    CHECK(pitch(idle) < 630);
    CHECK(pitch(ramp) > pitch(idle));
    CHECK(pitch(ramp) < pitch(full));
    CHECK(pitch(full) > 880);
    CHECK(pitch(full) < 1050);
    CHECK(level(full) > level(idle));
    CHECK(level(full) < .024);
}

TEST_CASE("turbine is local to the cabin and apron and leaves the distant engine and buffet unchanged") {
    for (bool fighter : {true,false}) for (float throttle : {0.f,1.f}) {
        const auto difference = [&](float distance) {
            auto mixed = sampleJet(fighter,throttle,distance,true);
            const auto original = sampleJet(fighter,throttle,distance,false);
            for (std::size_t i=0; i<mixed.size(); ++i) mixed[i] -= original[i];
            return level(mixed);
        };
        const double cabin = difference(4), apron = difference(12), chase = difference(25);
        CAPTURE(fighter);
        CAPTURE(throttle);
        CHECK(cabin > .004);
        CHECK(cabin < .022);
        CHECK(apron > .45 * cabin);
        CHECK(apron < .72 * cabin);
        CHECK(chase < .20 * cabin);
        CHECK(difference(30) == 0);
        CHECK(difference(125) == 0);
    }
}
