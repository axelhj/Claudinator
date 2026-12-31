#pragma once

#include "gen/airfield.hpp"
#include "people.hpp"
#include "play.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <chrono>
#include <thread>

TEST_CASE("aircrew can fire both weapons without spending infantry ammunition" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    const auto field = std::find_if(plan.airfields().begin(), plan.airfields().end(), [](const auto& a) { return a.military; });
    REQUIRE(field != plan.airfields().end());
    const People people(plan.seed());
    for (bool rotor : {false,true}) {
        CAPTURE(rotor);
        Play play(plan, &people);
        Camera camera;
        const auto stand = rotor ? gen::attackStand(*field) : gen::aircraftStand(*field);
        const auto craft = rotor ? gen::Craft::AttackHeli : gen::Craft::Fighter;
        const auto door = gen::craftSpec(craft).door;
        const glm::dvec2 right(-field->side.y, field->side.x);
        play.spawn(stand + right * double(door.x) - field->side * double(door.z), 0.f);
        const auto advance = [&] { play.update({}, {}, 1.f / 60.f, camera); };
        for (int i = 0; i < 5000 && !play.settled(); ++i) {
            advance();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        REQUIRE(play.settled());
        CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Missile));
        REQUIRE(play.toggleCar());
        REQUIRE(play.armedAircraft());
        CHECK(play.plane()->craft() == craft);
        // Fire while airborne. A bomb released on the apron hits the
        // launching fighter before the next release can be tested.
        play.teleport(field->gate(),camera);
        for (int i=0;i<6000 && !play.controllable();++i) {
            advance();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        REQUIRE(play.controllable());
        REQUIRE(play.plane()->altitude()>30.f);
        REQUIRE(play.shoot(camera));
        REQUIRE(play.fireAircraft(weapons::AirWeapon::Missile));
        CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Missile));
        CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Cannon));
        advance();
        CHECK(play.activeAirRounds() == 2);
        std::vector<weapons::Draw> draws;
        play.weaponDraws(camera, draws, true);
        for (const auto model : {weapons::Visual::Tracer, weapons::Visual::Missile})
            CHECK(std::count_if(draws.begin(), draws.end(), [&](const auto& d) { return d.visual == model; }) == 1);
        for (int i=1;i<20;++i) advance();
        CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Missile));
        advance();
        CHECK(play.fireAircraft(weapons::AirWeapon::Missile));
        CHECK(play.fireAircraft(weapons::AirWeapon::Cannon));
        CHECK(play.shotsFired() == 4);
        CHECK_FALSE(play.firePayload());
        for (int i=0;i<21;++i) advance();
        CHECK_FALSE(play.fireAircraft(rotor ? weapons::AirWeapon::Bomb : weapons::AirWeapon::Incendiary));
        REQUIRE(play.firePayload());
        CHECK(play.bombReleased(play.shotsFired())==!rotor);
        CHECK_FALSE(play.firePayload());
        const int ticks=rotor ? 21 : 39;
        for (int i=0;i<ticks-1;++i) advance();
        CHECK_FALSE(play.firePayload());
        advance();
        REQUIRE(play.firePayload());
        const int payload=play.shotsFired();
        CHECK(play.bombReleased(payload)==!rotor);
        REQUIRE(play.fireAircraft(weapons::AirWeapon::Cannon));
        CHECK_FALSE(play.bombReleased(play.shotsFired()));
        CHECK(play.bombReleased(payload)==!rotor);
        draws.clear();
        play.weaponDraws(camera,draws,true);
        const auto model=rotor ? weapons::Visual::Incendiary : weapons::Visual::Bomb;
        CHECK(std::any_of(draws.begin(),draws.end(),[&](auto& d){return d.visual==model;}));
        CHECK(play.inventory().ammo(weapons::Id::Pistol) == 600);
        CHECK_FALSE(play.inventory().owns(weapons::Id::Rocket));
        CHECK_FALSE(play.plane()->crashed());
    }
}
