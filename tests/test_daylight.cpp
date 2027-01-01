#include "daylight.hpp"

#include <doctest.h>

TEST_CASE("stars advance at one tenth of the sky clock without a jump at dawn") {
    using namespace dayclock;
    const auto phase=[](double t) { return double(at(t).uniforms()[9]); };
    for (double t:{0.,kMidday,kDay-1.,2350.,2410.,kMidnight,2540.,2620.,2698.}) {
        const double change=phase(t+1)-phase(t);
        const double arc=at(t+1).angle-at(t).angle;
        CHECK(change==doctest::Approx(.1*arc).epsilon(1.e-6));
    }
    constexpr double turn=2.*std::numbers::pi;
    for(int day=1;day<=10;++day) {
        const double dawn=kCycle*day;
        CHECK(std::abs(std::remainder(phase(dawn+.02)-phase(dawn-.02),turn))<.00002);
        CHECK(std::remainder(phase(dawn)-phase(dawn-kCycle),turn)==doctest::Approx(.1*turn));
    }
    CHECK(phase(kCycle*10)==doctest::Approx(phase(0)));
}

TEST_CASE("sunrise and sunset each take four and a half minutes around the horizon") {
    using namespace dayclock;
    CHECK(kFade==270.);
    for (double t:{0.,kDay,kCycle}) {
        const bool dawn=t!=kDay;
        CHECK(at(t-kTwilight).night==float(dawn));
        CHECK(at(t).night==doctest::Approx(.5f));
        CHECK(at(t+kTwilight).night==float(!dawn));
        CHECK(std::abs(at(t).sun.y)<1.e-5f);
        CHECK((at(t+1).sun.y>0)==dawn);
        CHECK(at(t+1).night!=at(t).night);
    }
}

TEST_CASE("the day clock: 37.5 min of day, 7.5 min of night, faded at dusk and dawn, wrapping round") {
    using namespace dayclock;
    CHECK(kDay == 2250.0);
    CHECK(kNight == 450.0);
    for (const double t : {kTwilight, 200., kMidday, kDay-kTwilight, kCycle*3+200.}) {
        const Light l = at(t);
        CHECK(l.light == doctest::Approx(1.0f));
        CHECK(l.night == doctest::Approx(0.0f));
        CHECK(l.glow == doctest::Approx(0.0f));
    }
    for (const double t : {kDay+kTwilight, kMidnight, kCycle-kTwilight, -180.}) {
        const Light l = at(t);
        CHECK(l.light == doctest::Approx(kNightLight));
        CHECK(l.night == doctest::Approx(1.0f));
        CHECK(l.glow == doctest::Approx(1.0f));
    }
    float last = 1.0f;
    for (double t = kDay-kTwilight; t <= kDay+kTwilight; t += 1.0) {
        const Light l = at(t);
        CHECK(l.light <= last + 1e-6f);
        CHECK(l.glow >= l.night);
        last = l.light;
    }
    CHECK(at(kCycle + kTwilight - 0.01).light == doctest::Approx(1.0f).epsilon(0.01));
}

TEST_CASE("the clock runs at real time through dusk and dawn") {
    double clock=0;
    for (int cycle=0;cycle<3;++cycle) {
        for (int s=0;s<2700;++s) {
            CHECK(dayclock::isNight(clock)==(s>=2250));
            clock=dayclock::advance(clock,1.);
        }
        CHECK(clock==(cycle+1)*2700.);
    }
    CHECK(dayclock::advance(2249.0, 6.0) == doctest::Approx(2255.0));
    CHECK(dayclock::advance(2699.0, 6.0) == doctest::Approx(2705.0));
    CHECK(dayclock::isNight(dayclock::kMidnight));
    CHECK_FALSE(dayclock::isNight(dayclock::morning(dayclock::kMidnight)));
    CHECK(dayclock::morning(dayclock::kMidnight) == dayclock::kCycle);
}
