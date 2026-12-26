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
