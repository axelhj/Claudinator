#include "minimap_range.hpp"
#include "world_atlas.hpp"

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

TEST_CASE("world atlas keeps all airport centres on screen and selectable from every region") {
    for (unsigned seed=0;seed<80;++seed) {
        const auto frames=town::catalogue(seed);
        for (auto size:{glm::dvec2(1280,720),glm::dvec2(960,720),glm::dvec2(720,960),glm::dvec2(2560,1080)}) {
            const town::atlas::Projection map(frames,size);
            for (const auto& frame:frames) {
                CAPTURE(seed); CAPTURE(frame.id);
                const auto p=map.centre[frame.id];
                CHECK(p.x>map.radius);
                CHECK(p.x<size.x-map.radius);
                CHECK(p.y>map.radius);
                CHECK(p.y+map.radius+map.font*2<size.y*.91);
                CHECK(map.hit(p)==frame.id);
                CHECK(map.hit(p+glm::dvec2(0.,map.radius+map.font))==frame.id);
            }
            CHECK_FALSE(map.hit({1.,1.}));
        }
    }
}

TEST_CASE("world atlas samples land and water independently of the active simulation") {
    using namespace town::atlas;
    const auto frames=town::catalogue(42);
    const auto image=coastlines(frames);
    REQUIRE(image.size()==4*sheet*sheet);
    for (const auto& f:frames) {
        const auto offset=cell(f.id)*pixels;
        int wet=0,dry=0;
        for (int y=0;y<pixels;y+=2) for (int x=0;x<pixels;x+=2) {
            const auto i=4*((offset.y+y)*sheet+offset.x+x);
            if (!image[i+3]) continue;
            if (image[i+2]>image[i+1]) ++wet;
            else ++dry;
        }
        CAPTURE(f.id);
        CHECK(wet>200);
        CHECK(dry>200);
    }
}
