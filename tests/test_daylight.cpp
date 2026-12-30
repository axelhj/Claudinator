#include "daylight.hpp"

#include <doctest.h>

TEST_CASE("stars advance at one tenth of the sky clock without a jump at dawn") {
    using namespace dayclock;
    const auto phase=[](double t) { return double(at(t).uniforms()[9]); };
    for (double t:{0.,375.,749.,776.,801.,825.,855.,885.,898.}) {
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
