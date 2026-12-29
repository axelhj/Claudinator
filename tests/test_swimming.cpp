#include "boat_physics.hpp"
#include "swimming.hpp"

#include <doctest.h>

namespace {

using phys::Player;
using phys::PlayerInput;
using phys::World;
constexpr float dt = World::kStep;

TEST_CASE("swimming uses offshore swell and the correct local inland water level") {
    terrain::Island land(42);
    const auto at = glm::mix(land.straitMain(), land.straitFar(), .5);
    REQUIRE(land.ground(at) < -2.);
    for (const float t : {1.f, 4.f, 10.f}) {
        const auto level = phys::swimSurface(land, at, t);
        REQUIRE(level);
        CHECK(*level == doctest::Approx(sea::height(at,t)));
    }
    CHECK_FALSE(phys::swimSurface(land,grid::kTownCentre,0));

    land.setPonds({{{1200,300},{1,0},{22,18},31.f,3.f}});
    const auto pond = phys::swimSurface(land,{1200,300},8);
    REQUIRE(pond);
    CHECK(*pond == doctest::Approx(31.));
    CHECK_FALSE(phys::swimSurface(land,{1200,317},8)); // ankle deep

    land.setWatershed(terrain::Watershed({{91, {{400,-100},19.,16.}, {{400,100},18.,16.}}}));
    const auto river = phys::swimSurface(land,{400,0},2);
    REQUIRE(river);
    CHECK(*river == doctest::Approx(18.5));

    town::Lake lake;
    lake.surface = 32.f;
    lake.origin = lake.lo = {400,400};
    lake.hi = {432,432};
    lake.depths.resize(town::Lake::kSide*town::Lake::kSide,3.f);
    land.setLake(std::move(lake));
    land.setGroundProfile([](std::uint64_t,glm::dvec2) { return 29.; });
    const auto basin = phys::swimSurface(land,{410,410},6);
    REQUIRE(basin);
    CHECK(*basin == doctest::Approx(32.));
    CHECK_FALSE(phys::swimSurface(land,{440,410},6));
}

TEST_CASE("a falling player catches the swell and treads water with their head above the waves") {
    World world;
    const glm::dvec2 at(53400,-62000);
    Player player(world, {at.x,4.,at.y});
    player.launch({0,-20,0});
    double error = 0.;
    for (int i=0; i<900; ++i) {
        const float h = sea::height(at,i*dt);
        player.step({},dt,h);
        world.step();
        if (i>60) error = std::max(error, std::abs(player.position().y + Player::kSwimDepth - h));
    }
    CHECK(player.swimming());
    CHECK(error < .13);
    CHECK_FALSE(player.onGround());
    player.teleport({4.,2.,5.});
    CHECK_FALSE(player.swimming());
    player.step({},dt,.25);
    CHECK_FALSE(player.swimming());
    CHECK(player.velocity().y < 0.f);
}

TEST_CASE("swimming strokes follow movement, sprint, and stop without spraying while idle") {
    World world;
    Player player(world, {0, 60.-Player::kSwimDepth, 0});
    fx::Particles spray;
    PlayerInput input;
    const auto step = [&](int count) {
        for (int i=0;i<count;++i) {
            phys::stepSwimmer(player,input,dt,60.,spray);
            world.step();
            spray.update({}, {}, dt);
        }
    };
    step(1);
    REQUIRE(player.swimming());
    const auto burst = spray.all().size();
    REQUIRE(burst > 0);
    for (const auto& p : spray.all()) {
        CHECK(p.pos.y > 60.);
        CHECK(p.life < .6f);
    }
    step(48);
    CHECK(spray.all().empty());
    input.move = {1,1};
    input.jump = true;
    step(120);
    const auto v = player.velocity();
    CHECK(v.x > 0.f);
    CHECK(v.z == doctest::Approx(v.x));
    CHECK(glm::length(v) == doctest::Approx(Player::kSwimSpeed).epsilon(.001));
    CHECK(player.position().y == doctest::Approx(60.-Player::kSwimDepth));
    input.sprint = true;
    input.move = {-1,0};
    step(120);
    CHECK(player.velocity().x == doctest::Approx(-Player::kFastSwimSpeed).epsilon(.001));
    CHECK(std::abs(player.velocity().z) < .001f);
    CHECK(std::abs(player.yaw() + 1.5708f) < .001f);
    spray.clear();
    step(20);
    CHECK_FALSE(spray.all().empty());
    CHECK(spray.all().size() < burst);
    CHECK(spray.takeGlassBreaks().empty());
    input = {};
    step(120);
    CHECK(glm::length(player.velocity()) < .001f);
    CHECK(spray.all().empty());
}

TEST_CASE("walk down a sloping bank, swim out, turn, and walk back up") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p) { return .5-.25*p.x; });
    land.setPonds({{{12,10},{1,0},{11,8},0.f,3.f}});
    World world;
    gen::CellColliders bank;
    bank.triangles = {{0,.5,0}, {0,.5,20}, {20,-4.5,0}, {20,-4.5,0}, {0,.5,20}, {20,-4.5,20}};
    world.addStatic(bank);
    Player player(world, {1.,.26,10.});
    int transitions = 0;
    const auto step = [&](int count, float direction) {
        for (int i=0;i<count;++i) {
            const bool before = player.swimming();
            const auto level = phys::swimSurface(land, {player.position().x,10}, i*dt);
            player.step({.move={direction,0}},dt,level);
            world.step();
            transitions += before != player.swimming();
        }
    };
    step(16,0);
    REQUIRE(player.onGround());
    step(150,1);
    REQUIRE(player.swimming());
    CHECK(player.position().x > 8.);
    CHECK(player.position().y == doctest::Approx(-Player::kSwimDepth).epsilon(.01));
    step(210,-1);
    CHECK_FALSE(player.swimming());
    CHECK(player.onGround());
    CHECK(player.position().x < 5.);
    CHECK(transitions == 2);
}

TEST_CASE("a swimmer collides with the quay and can walk on its deck over deep water") {
    World world;
    gen::CellColliders quay;
    quay.boxes.push_back({{8,-.25f,0},{4,1,5}});
    world.addStatic(quay);
    Player player(world, {1,-Player::kSwimDepth,0});
    for (int i=0; i<150; ++i) {
        player.step({.move={1,0}},dt,0.);
        world.step();
    }
    REQUIRE(player.swimming());
    CHECK(player.position().x == doctest::Approx(4.-Player::kRadius).epsilon(.01));
    player.teleport({8,.78,0});
    for (int i=0; i<20; ++i) {
        player.step({},dt,0.);
        world.step();
    }
    CHECK(player.onGround());
    CHECK_FALSE(player.swimming());
    CHECK(player.position().y == doctest::Approx(.75).epsilon(.04));
}

TEST_CASE("a swimmer cannot pass through a floating boat") {
    World world;
    constexpr auto kind = gen::BoatKind::Motor;
    phys::Boat boat(world,kind, {5,sea::height({5,0},0),0},0);
    Player player(world,{0,-Player::kSwimDepth,0});
    for (int i=0; i<180; ++i) {
        const float t = i*dt;
        boat.step({},t);
        boat.moor({5,0},{0,1});
        player.step({.move={1,0},.sprint=true},dt,sea::height({player.position().x,0},t));
        world.step();
        boat.afterStep();
    }
    CHECK(player.swimming());
    CHECK(player.position().x > 2.);
    CHECK(boat.position().x - player.position().x > gen::boatSize(kind).beam*.35);
}

TEST_CASE("airborne travel sweeps the capsule at a supplied velocity and preserves interpolation") {
    World world;
    gen::CellColliders floor;
    floor.boxes.push_back({{0,-.5f,0},{10,.5f,10}});
    world.addStatic(floor);
    Player player(world,{0,4,0});
    player.travel({6,-30,0},dt);
    world.step();
    CHECK(player.position().x == doctest::Approx(.1));
    CHECK(player.position().y == doctest::Approx(3.5));
    CHECK(player.drawnPosition(.5f).y == doctest::Approx(3.75));
    for (int i=0; i<5; ++i) {
        player.travel({0,-87,0},dt);
        world.step();
    }
    CHECK(player.onGround());
    CHECK(std::abs(player.position().y) < .04);
    CHECK_FALSE(player.swimming());
}

}
