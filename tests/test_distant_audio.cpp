#include "audio/distant_blast.hpp"

#include <doctest.h>

#include <cmath>

namespace {

struct Sky {
    audio::Mixer mixer;
    audio::BlastArrivals arrivals;
    std::vector<blast::Event> log;
    const glm::dvec3 ear{3000000.17,163.,-2000000.33};
    Sky() { mixer.setListener({ear,{1,0,0}}); }
    void add(double distance,bool heavy) {
        log.push_back({ear+glm::dvec3(distance,-1,0),heavy});
        tick(0.);
    }
    void tick(double elapsed,bool running = true) { arrivals.update(mixer,log,elapsed,running); }
    std::size_t voices() const { return mixer.voices(); }
    std::vector<float> sample(int n = audio::kRate/4) {
        std::vector<float> signal(std::size_t(2*n),0.f);
        mixer.render(signal.data(),n);
        return signal;
    }
};

double rms(const std::vector<float>& s,int channel,bool delta = false) {
    double sum = 0;
    for (std::size_t i = std::size_t(channel)+2; i < s.size(); i+=2) {
        const double value = delta ? s[i]-s[i-2] : s[i];
        sum += value*value;
    }
    return std::sqrt(2.*sum/s.size());
}

}

TEST_CASE("near explosions keep the original blast waveform without a second voice") {
    Sky sky;
    sky.add(-10.,false);
    sky.tick(.031);
    REQUIRE(sky.voices() == 1);
    audio::Mixer original;
    original.setListener(sky.mixer.listener());
    original.play(std::make_unique<audio::Blast>(rng::hash(0,0)),sky.ear-glm::dvec3(10,0,0),1.f,1200.f);
    auto mixed = sky.sample();
    std::vector<float> dry(mixed.size());
    original.render(dry.data(),int(dry.size()/2));
    CHECK(mixed == dry);
}

TEST_CASE("blast reports reach a moving listener once and pan relative to its current facing") {
    Sky sky;
    sky.add(-3430.,true);
    sky.tick(8.);
    CHECK(sky.voices() == 0);
    // Fly 343 metres towards the wave during the ninth second.
    const auto at = sky.ear-glm::dvec3(343,0,0);
    sky.mixer.setListener({at,{1,0,0}});
    sky.tick(.9);
    CHECK(sky.voices() == 0);
    sky.tick(.101);
    REQUIRE(sky.voices() == 1);
    auto a = sky.sample();
    CHECK(rms(a,0) > .005);
    CHECK(rms(a,1) < 1e-6);
    sky.mixer.setListener({at,{-1,0,0}});
    sky.tick(.2);
    sky.sample(500);
    auto b = sky.sample();
    CHECK(rms(b,0) < 1e-6);
    CHECK(rms(b,1) > .001);
    sky.tick(9.);
    CHECK(sky.voices() == 1);
    sky.sample(6*audio::kRate);
    sky.tick(.1);
    CHECK(sky.voices() == 0);
}

TEST_CASE("blast propagation and tails pause, region resets discard old events and teleports skip passed waves") {
    Sky sky;
    sky.add(343.,false);
    sky.tick(.5);
    sky.tick(5.,false);
    sky.tick(.49);
    CHECK(sky.voices() == 0);
    sky.tick(.02);
    CHECK(sky.voices() == 1);
    sky.tick(8.,false);
    CHECK(rms(sky.sample(),1) == 0.);
    sky.tick(0.);
    CHECK(rms(sky.sample(),1) > .001);
    sky.add(-14000.,true);
    sky.arrivals.reset(sky.mixer,sky.log.size(),12);
    sky.tick(50.);
    CHECK(sky.voices() == 0);
    sky.add(8000.,true);
    sky.tick(10.);
    sky.mixer.setListener({sky.ear+glm::dvec3(7995.,0,0),{1,0,0}});
    sky.tick(.02);
    CHECK(sky.voices() == 0);
}

TEST_CASE("heavy blasts have a longer reach and distant rolls lose level and high frequencies") {
    const auto report = [](double d,bool bomb) {
        Sky sky;
        sky.add(d,bomb);
        sky.tick(d/343.-.001);
        CHECK(sky.voices() == 0);
        sky.tick(.002);
        return sky.sample();
    };
    const auto near = report(5.,false), medium = report(1500.,false);
    const auto far = report(13000.,false), bomb = report(13000.,true);
    CHECK(rms(near,1) > .1);
    CHECK(rms(near,1) > rms(medium,1));
    CHECK(rms(medium,1) > rms(far,1));
    CHECK(rms(far,1) > .001);
    CHECK(rms(bomb,1) > rms(far,1));
    CHECK(rms(far,1,true)/rms(far,1) < .4*rms(near,1,true)/rms(near,1));
    CHECK(rms(report(16100.,false),1) == 0.);
    CHECK(rms(report(28500.,true),1) > .0005);
    CHECK(rms(report(30001.,true),1) == 0.);
}

TEST_CASE("distant blast lift preserves the first kilometre and keeps levels falling to silence") {
    const audio::BlastProfile profile;
    for (const bool bomb : {false,true}) {
        const auto lift = [&](float metres) {
            const float previous = (audio::Mixer::kNear/15.f)*std::pow(15.f/metres,bomb ? .27f : .35f);
            return 20.f*std::log10(profile.gain(bomb,metres)/previous);
        };
        CHECK(lift(343.f) == 0.f);
        CHECK(lift(1000.f) == 0.f);
        CHECK(lift(4000.f) == doctest::Approx(2.f).epsilon(.005));
        CHECK(lift(13000.f) == doctest::Approx(3.71f).epsilon(.005));
        if (bomb) CHECK(lift(24010.f) == doctest::Approx(4.f).epsilon(.005));
        float last = 1.f;
        for (float d=100.f; d<=profile.reach(bomb); d+=100.f) {
            const float gain = profile.gain(bomb,d)*audio::distanceGain(d,profile.reach(bomb),d);
            REQUIRE(gain < last);
            last = gain;
        }
        CHECK(last == 0.f);
    }
}

TEST_CASE("blast queue honors custom reach, bounds overlapping reports and makes room for close blasts") {
    Sky sky;
    sky.arrivals = audio::BlastArrivals({.soundSpeed=100.,.shellReach=1000.f});
    sky.add(1050.,false);
    sky.tick(11.);
    CHECK(sky.voices() == 0);
    for (int i=0; i<120; ++i) sky.add(-800.,false);
    sky.tick(8.);
    CHECK(sky.voices() == 16);
    sky.add(4.,true);
    sky.tick(.041);
    CHECK(sky.voices() == 16);
    CHECK(rms(sky.sample(),1) > .1);
}
