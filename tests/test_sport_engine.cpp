#include "audio/effects.hpp"
#include <doctest.h>
#include <cmath>
#include <vector>

namespace {
using Engine = audio::Engine;
constexpr auto sport = Engine::Layout::SportFour;

std::vector<float> sample(Engine& source, int ms) {
    std::vector<float> output(ms * audio::kRate / 1000);
    source.render(output.data(), int(output.size()));
    return output;
}

double rms(const std::vector<float>& signal) {
    double sum = 0.;
    for (float v : signal) sum += v*v;
    return std::sqrt(sum / signal.size());
}

// Measure one crank order over an integral number of four-stroke cycles.
double amplitude(const std::vector<float>& signal, double frequency) {
    double x = 0., y = 0.;
    for (std::size_t i = 0; i < signal.size(); ++i) {
        const double t = 6.28318530718 * frequency * i / audio::kRate;
        x += signal[i]*std::cos(t);
        y += signal[i]*std::sin(t);
    }
    return 2.*std::hypot(x,y) / signal.size();
}
}

TEST_CASE("supersport exhaust carries both revolutions under the inline four firing tone") {
    for (int rpm : {3600, 6000, 9000, 13200}) {
        Engine engine(42);
        engine.set(float(rpm), 1.f, sport, 3);
        sample(engine, 400);
        const auto signal = sample(engine, 200);
        const double cycle = amplitude(signal, rpm/120.);
        const double crank = amplitude(signal, rpm/60.);
        const double firing = amplitude(signal, rpm/30.);
        MESSAGE(rpm, " rpm, cycle ", cycle, ", crank ", crank, ", firing ", firing, ", rms ", rms(signal));
        if (rpm==6000) {
            CHECK(cycle>.25);
            CHECK(crank>.43);
        }
        CHECK(cycle > .08);
        CHECK(crank > .16);
        CHECK(firing > crank);
        CHECK(firing > .35);
        CHECK(rms(signal) < .7);
        engine.set(float(rpm), 0.f, sport, 3);
        sample(engine, 300);
        CHECK(rms(sample(engine, 200)) < .7*rms(signal));
    }
}

TEST_CASE("each supersport upshift cuts ignition once, even when frames repeat") {
    Engine engine(7);
    engine.set(13000, 1.f, sport, 1);
    sample(engine, 300);
    for (int gear = 2; gear <= 6; ++gear) {
        const auto before = rms(sample(engine, 80));
        REQUIRE(before > .3);
        engine.set(12800, 1.f, sport, gear);
        sample(engine, 10);
        CHECK(rms(sample(engine, 50)) < .32*before);
        engine.set(11100, 1.f, sport, gear);
        sample(engine, 20);
        CHECK(rms(sample(engine, 35)) > .8*before);
        engine.set(13000, 1.f, sport, gear);
        sample(engine, 160);
    }
    engine.set(12000, 1.f, sport, 5);
    CHECK(rms(sample(engine, 50)) > .3);
}

TEST_CASE("twin exhaust cuts once under load and returns as the selected clutch engages") {
    struct Twin { Engine::Layout layout; int gears, rpm, cut; };
    for (auto bike : {Twin{Engine::Layout::CruiserTwin,4,6300,120},
                      Twin{Engine::Layout::CafeTwin,5,9700,100},
                      Twin{Engine::Layout::CafeSportTwin,6,11700,80}}) {
        CAPTURE(bike.gears);
        Engine engine(42);
        engine.set(float(bike.rpm),1.f,bike.layout,1);
        sample(engine,400);
        for (int gear=2;gear<=bike.gears;++gear) {
            CAPTURE(gear);
            const auto steady=rms(sample(engine,80));
            REQUIRE(steady>.25);
            engine.set(float(bike.rpm),1.f,bike.layout,gear);
            sample(engine,30);
            const auto cut=rms(sample(engine,bike.cut-35))/steady;
            MESSAGE("cut for ",bike.cut," ms, relative rms ",cut);
            CHECK(cut>.025);
            CHECK(cut<.44);
            if (bike.gears==4) CHECK(cut>.21);
            if (bike.gears==6) CHECK(cut<.16);
            engine.set(bike.rpm*.8f,1.f,bike.layout,gear);
            sample(engine,15);
            // Repeated frame updates must not restart the cut.
            CHECK(rms(sample(engine,40))>.62*steady);
            engine.set(float(bike.rpm),1.f,bike.layout,gear);
            sample(engine,220);
        }
        engine.set(float(bike.rpm),1.f,bike.layout,bike.gears-1);
        CHECK(rms(sample(engine,70))>.25);
    }
}

TEST_CASE("twin upshifts off throttle and initial voice assignment do not mute firing") {
    for (const auto layout : {Engine::Layout::CruiserTwin,Engine::Layout::CafeTwin,
                              Engine::Layout::CafeSportTwin}) {
        Engine idle(7), reference(7);
        idle.set(5000,0,layout,1);
        reference.set(5000,0,layout,0);
        CHECK(sample(idle,300)==sample(reference,300));
        idle.set(4500,0,layout,2);
        reference.set(4500,0,layout,0);
        CHECK(sample(idle,200)==sample(reference,200));
    }
}
