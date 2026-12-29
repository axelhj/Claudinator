#include "minimap_range.hpp"

#include <doctest.h>

TEST_CASE("minimap: hover, vertical flight and drift keep nearby streets in view") {
    for (bool metro : {false,true}) {
        CHECK(hud::flightRange({0,0,0},metro)==200.f);
        CHECK(hud::flightRange({0,-100,0},metro)==200.f);
        CHECK(hud::flightRange({1,30,-2},metro)==200.f);
        CHECK(hud::flightRange({-6,0,8},metro)==340.f);
        CHECK(hud::flightRange({0,10,30},metro)==740.f);
        CHECK(hud::flightRange({60,0,0},metro)==1340.f);
        CHECK(hud::flightRange({0,0,500},metro)==(metro ? 9000.f : 5000.f));
    }
}

TEST_CASE("minimap: smooth zoom returns to street scale at different frame rates") {
    for (int fps : {30,60,144}) {
        float range=9000.f;
        for (int i=0;i<2*fps;++i) {
            const float next=hud::smoothRange(range,200.f,1.f/fps);
            CHECK(next<range);
            CHECK(next>=200.f);
            if (i==fps-1) CHECK(next==doctest::Approx(hud::smoothRange(9000.f,200.f,1.f)));
            range=next;
        }
        CHECK(range<204.f);
        CHECK(hud::smoothRange(range,9000.f,0.f)==range);
        const float wider=hud::smoothRange(range,9000.f,1.f/fps);
        CHECK(wider>range);
        CHECK(wider<300.f);
    }
}
