#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>
#include "draw.hpp"
#include "host.hpp"
#include <limits>
#include <stdexcept>

TEST_CASE("the host reports invalid seeds and script locations, then recovers") {
    Host host;
    CHECK_THROWS_WITH_AS(host.start(0,0), doctest::Contains("terrain.lua"), std::runtime_error);
    CHECK_THROWS_AS(host.start(1,-1), std::runtime_error);
    CHECK_THROWS_AS(host.run("tests/missing.lua"), std::runtime_error);
    host.start(42,0);
    const auto result=host.finish();
    host.start(42,37);
    CHECK(host.finish()==result);
}

TEST_CASE("zoom keeps the cursor fixed, clamps pan and ignores the report") {
    Camera c;
    c.zoom(1260,400,1);
    CHECK(c.scale==1);
    c.zoom(700,300,3);
    CHECK(c.scale>1);
    CHECK(700*c.scale+c.x==doctest::Approx(700));
    CHECK((300-Camera::top)*c.scale+c.y==doctest::Approx(300-Camera::top));
    c.zoom(12,120,std::numeric_limits<float>::quiet_NaN());
    c.zoom(12,120,100);
    CHECK(c.scale==960);
    c.pan(-1500000,1500000);
    CHECK(c.x==-959*Camera::width);
    CHECK(c.y==0);
    c.zoom(12,120,-100);
    CHECK(c.x==0);
    CHECK(c.y==0);
    CHECK(c.scale==1);
}

TEST_CASE("map reservations, terrain effects and crossing rules") {
    Host host;
    CHECK_NOTHROW(host.run("tests/terrain.lua"));
}

TEST_CASE("simultaneous casualties, discovery, pressure and economy") {
    Host host;
    CHECK_NOTHROW(host.run("tests/rules.lua"));
}

TEST_CASE("individual movement, casualty identity and geographic scale") {
    Host host;
    CHECK_NOTHROW(host.run("tests/soldiers.lua"));
}

TEST_CASE("timed orders, bounded splines and delayed drone impacts") {
    Host host;
    CHECK_NOTHROW(host.run("tests/timing.lua"));
}

TEST_CASE("fixed-wing missions, intelligence, flight paths and operating bills") {
    Host host;
    CHECK_NOTHROW(host.run("tests/aircraft.lua"));
}

TEST_CASE("carrier movement, discovery, command reports and turn voting") {
    Host host;
    CHECK_NOTHROW(host.run("tests/vehicles.lua"));
    CHECK_NOTHROW(host.run("tests/governor.lua"));
}

TEST_CASE("observer playback cannot influence the result") {
    Host host;
    CHECK_NOTHROW(host.run("tests/playback.lua"));
}

TEST_SUITE("full") {
    TEST_CASE("seed sweeps preserve map and battle invariants") {
        Host host;
        CHECK_NOTHROW(host.run("tests/matches.lua"));
    }
}

TEST_CASE("SDL drawing rejects corrupt primitives and still renders a zoomed frame") {
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_CreateSurface(1440,900,SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    REQUIRE(surface);
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    REQUIRE(renderer);
    Host host(renderer.get());
    host.run("tests/draw.lua");
    host.start(42,35);
    host.zoom(450,380,5);
    host.pan(-32,14);
    host.frame(0.2,1,false);
    host.resetCamera();
    host.frame(0,1,true);
    CHECK(SDL_FlushRenderer(renderer.get()));
    Uint8 r=0,g=0,b=0,a=0;
    REQUIRE(SDL_ReadSurfacePixel(surface.get(),12,12,&r,&g,&b,&a));
    CHECK(r==0x10);
    CHECK(g==0x1b);
    CHECK(b==0x26);
}
