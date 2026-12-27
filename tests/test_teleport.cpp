#include "play.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <chrono>
#include <thread>

namespace {
bool settleAfterTravel(Play& play, Camera& camera) {
    for (int i = 0; i < 6000 && !play.settled(); ++i) {
        play.update({}, {}, 1.0f / 60.0f, camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return play.settled();
}
}

TEST_CASE("map teleport: distant arrival on foot and in a helicopter") {
    const auto& plan = plan42();
    REQUIRE(plan.station().has_value());
    Play play(plan, nullptr);
    Camera camera;
    play.spawn(plan.station()->pad(), 0.0f);
    REQUIRE(settleAfterTravel(play, camera));
    const auto target = plan.airfields().back().gate();
    SUBCASE("an occupied helicopter stays airborne") {
        REQUIRE(play.toggleCar());
        const auto* aircraft = play.plane();
        REQUIRE(aircraft != nullptr);
        play.teleport(target, camera);
        for (int i = 0; i < 6000 && !play.controllable(); ++i) {
            play.update({}, {}, 1.0f / 60.0f, camera);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        REQUIRE(play.plane() == aircraft);
        const auto p = aircraft->precisePosition();
        CHECK(glm::distance(glm::dvec2(p.x, p.z), target) < 1.0);
        CHECK(aircraft->altitude() > 35.0f);
    }
    SUBCASE("on foot streams the gate before resuming") {
        play.teleport(target, camera);
        CHECK_FALSE(play.controllable());
        REQUIRE(settleAfterTravel(play, camera));
        const auto p = play.drawnFeet();
        CHECK(glm::distance(glm::dvec2(p.x, p.z), target) < 0.4);
        CHECK(std::abs(p.y - plan.airfields().back().height) < 0.3);
    }
    SUBCASE("an open sea click finds dry land") {
        const auto wet = plan.island().beachDir() * 4000.0;
        REQUIRE(plan.island().ground(wet) < 0);
        play.teleport(wet, camera);
        REQUIRE(settleAfterTravel(play, camera));
        CHECK(play.drawnFeet().y > 0);
    }
    CHECK(play.health() == 1.0f);
    CHECK(play.controllable());
}

TEST_CASE("map teleport: a fighter leaves the apron at flying speed") {
    phys::World world;
    phys::Aircraft jet(world, gen::Craft::Fighter, plan42().island(), {0, 500, 0}, 0.47f);
    const glm::dvec3 target(480123.25, 3000, -180321.75);
    jet.teleport(target);
    CHECK(glm::distance(jet.precisePosition(0.0f), target) < 0.01);
    world.step();
    jet.afterStep();
    CHECK_FALSE(jet.crashed());
    CHECK(glm::length(jet.velocity()) > jet.spec().vTakeoff);
}

TEST_CASE("map teleport: a driver arrives in the same car facing the same way") {
    const auto& plan = plan42();
    Play play(plan, nullptr);
    Camera camera;
    float yaw = 0.0f;
    const auto start = Play::onSidewalk(plan, {0.0, 0.0}, yaw);
    play.spawn(start, yaw);
    REQUIRE(settleAfterTravel(play, camera));
    REQUIRE(play.toggleCar(85.0f));
    for (int i = 0; i < 900 && !play.driving(); ++i) play.update({}, {}, 1.0f / 60.0f, camera);
    REQUIRE(play.driving());
    const auto* car = play.car();
    const float heading = car->heading();
    const auto target = plan.airfields().back().gate();
    play.teleport(target, camera);
    for (int i = 0; i < 6000 && !play.controllable(); ++i) {
        play.update({}, {}, 1.0f / 60.0f, camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(play.controllable());
    REQUIRE(play.driving());
    REQUIRE(play.car() == car);
    const auto p = car->precisePosition();
    CHECK(glm::distance(glm::dvec2(p.x, p.z), target) < 0.4);
    CHECK(std::cos(car->heading() - heading) > 0.999f);
    CHECK(glm::length(car->velocity()) < 1.0f);
}

TEST_CASE("camera keys preserve independent walking and vehicle choices across boarding and travel") {
    using View = CarCamera::View;
    const auto& plan = plan42();
    Play play(plan, nullptr);
    Camera camera;
    float yaw = 0.f;
    const auto at = Play::onSidewalk(plan, {0., 0.}, yaw);
    play.spawn(at, yaw);
    REQUIRE(settleAfterTravel(play, camera));
    play.cameraKey(View::FirstPerson);
    REQUIRE(play.firstPerson());
    CHECK(play.vehicleView() == View::Behind);

    const auto changeSeat = [&](bool driving) {
        REQUIRE(play.toggleCar(85.f));
        for (int i = 0; i < 900 && (driving ? !play.driving() : !play.onFoot()); ++i)
            play.update({}, {}, 1.f/60.f, camera);
        REQUIRE(play.driving() == driving);
        REQUIRE(play.onFoot() != driving);
    };
    changeSeat(true);
    CHECK_FALSE(play.firstPerson());
    play.cameraKey(View::Behind);
    CHECK(play.vehicleView() == View::BehindFar);
    changeSeat(false);
    CHECK(play.firstPerson());
    play.cameraKey(View::Behind);
    CHECK_FALSE(play.firstPerson());
    changeSeat(true);
    CHECK(play.vehicleView() == View::BehindFar);
    play.cameraKey(View::FirstPerson);
    changeSeat(false);
    CHECK_FALSE(play.firstPerson());
    CHECK(play.vehicleView() == View::FirstPerson);
    play.cameraKey(View::FirstPerson);
    Play next(plan, nullptr);
    next.inheritCameraModes(play);
    next.spawn(at,yaw);
    REQUIRE(settleAfterTravel(next,camera));
    CHECK(next.firstPerson());
    CHECK(next.vehicleView() == View::FirstPerson);
}
