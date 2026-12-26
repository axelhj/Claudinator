#include "anim/knife_pose.hpp"
#include "gen/weapon.hpp"
#include "mesh_checks.hpp"
#include "people.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include "weapons.hpp"

#include <doctest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <numbers>
#include <thread>

using weapons::Id;

TEST_CASE("weapon selection cycles owned items and spends ammo at the configured rate") {
    weapons::Inventory inv;
    CHECK(inv.owns(Id::Knife));
    CHECK(inv.selected() == Id::Pistol);
    CHECK_FALSE(inv.select(5));
    const int ammo = inv.ammo(Id::Pistol);
    REQUIRE(inv.fire(false));
    CHECK(inv.ammo(Id::Pistol) == ammo - 1);
    CHECK_FALSE(inv.fire(false));
    inv.update(1.0f, false);
    CHECK_FALSE(inv.fire(true));
    inv.receive(Id::HeavyPistol);
    CHECK(inv.selected() == Id::HeavyPistol);
    REQUIRE(inv.select(2));
    CHECK(inv.selected() == Id::Pistol);
    REQUIRE(inv.cycle(-1));
    CHECK(inv.selected() == Id::Knife);
    REQUIRE(inv.fire(false));
    CHECK(inv.slash() == 0.0f);
    CHECK(inv.ammo(Id::Knife) == 0);
    inv.update(2.1f, false);
    CHECK(inv.panel() == 0.0f);
    CHECK(inv.slash() == 1.0f);
}

TEST_CASE("minigun spins up before firing and winds down when released") {
    weapons::Inventory inv;
    inv.receive(Id::Rotary);
    CHECK_FALSE(inv.fire(false));
    inv.update(.23f, true);
    CHECK(inv.spin() == doctest::Approx(.5f));
    CHECK_FALSE(inv.fire(true));
    inv.update(.24f, true);
    REQUIRE(inv.fire(true));
    CHECK_FALSE(inv.fire(true));
    inv.update(.4f, false);
    CHECK(inv.spin() == 0.0f);
    CHECK_FALSE(inv.fire(true));
}

TEST_CASE("military aprons have one table with the three special weapons") {
    const auto& plan = plan42();
    const auto supply = weapons::supplies(plan), repeat = weapons::supplies(plan);
    const auto& pickups = supply.pickups;
    REQUIRE(pickups.size() == repeat.pickups.size());
    REQUIRE_FALSE(pickups.empty());
    CHECK(glm::length(glm::dvec2(pickups.front().at.x, pickups.front().at.z) - grid::kTownCentre) == doctest::Approx(18.0));
    for (std::size_t i = 0; i < pickups.size(); ++i) {
        CHECK(pickups[i].id == repeat.pickups[i].id);
        CHECK(pickups[i].at == repeat.pickups[i].at);
        CHECK(pickups[i].tableYaw.has_value() == (pickups[i].id >= Id::Rocket));
    }
    std::size_t tableIndex = 0;
    for (const auto& field : plan.airfields()) {
        if (!field.military) continue;
        REQUIRE(tableIndex < supply.tables.size());
        const auto& table = supply.tables[tableIndex++];
        const glm::dvec2 centre(table.base.x, table.base.z);
        CHECK(field.paved(centre));
        CHECK(glm::distance(centre, field.gate()) < 25.0);
        std::vector<Id> onTable;
        for (const auto& pickup : pickups) {
            const auto local = pickup.at - table.base;
            if (glm::length(glm::dvec2(local.x, local.z)) >= 1.65) continue;
            REQUIRE(pickup.tableYaw);
            CHECK(local.y >= weapons::kTableTop);
            onTable.push_back(pickup.id);
        }
        const std::vector<Id> expected{Id::Rocket, Id::Flame, Id::Rotary};
        CHECK(onTable == expected);
    }
    CHECK(tableIndex == supply.tables.size());
    CHECK(tableIndex > 0);
}

TEST_CASE("starter tables have a reachable place for each of the seven town weapons") {
    const auto site = weapons::starter(plan42());
    REQUIRE(site);
    std::vector<weapons::Pickup> pickups;
    weapons::addStarterPickups(pickups, *site);
    REQUIRE(pickups.size() == std::size_t(Id::Rocket));
    std::array<bool, std::size_t(Id::Rocket)> seen{};
    for (std::size_t i = 0; i < pickups.size(); ++i) {
        const auto& pickup = pickups[i];
        REQUIRE(pickup.tableYaw);
        REQUIRE(pickup.id < Id::Rocket);
        auto& got = seen[std::size_t(pickup.id)];
        CHECK_FALSE(got);
        got = true;
        const auto local = pickup.at - site->tables[i / 4].base;
        CHECK(local.y >= weapons::kTableTop);
        CHECK(glm::length(glm::dvec2(local.x, local.z)) < 1.4);
        CHECK(glm::distance(site->spawn, glm::dvec2(pickup.at.x, pickup.at.z)) < 7.0);
    }
}

TEST_CASE("knife cut travels diagonally between wind-up and follow-through") {
    const auto start = anim::knifePose(.2f), mid = anim::knifePose(.375f), end = anim::knifePose(.55f);
    CHECK(end.offset.x < start.offset.x);
    CHECK(end.offset.y < start.offset.y);
    CHECK(glm::length(mid.offset - (start.offset + end.offset) * .5f) < .00001f);
    CHECK(glm::length(anim::knifePose(0).offset) < .00001f);
    CHECK(glm::length(anim::knifePose(1).offset) < .00001f);
}

TEST_CASE("weapon models keep the original profiles, grips and finishes") {
    // Muzzle or tip distance in front of the grip. Variants in the same
    // family shared geometry in the original renderer.
    constexpr std::array<float, weapons::kCount> reach{
        .34f, .1955f, .1955f, .34f, .544f, .544f, .544f, .714f, 1.10f, 1.17f
    };
    for (int i = 0; i < weapons::kCount; ++i) {
        CAPTURE(i);
        const auto id = Id(i);
        const auto model = gen::weaponParts(id);
        mesh_checks::checkValid(model.body, 0.5f);
        CHECK(model.barrels.empty() == (id != Id::Rotary));
        const auto has = [&](Material material) {
            return std::any_of(model.body.begin(), model.body.end(), [&](const auto& v) {
                return v.material == std::uint32_t(material);
            });
        };
        CHECK(has(Material::Rubber));
        CHECK(has(Material::Aluminum));
        CHECK(has(Material::TrimPaint) == (id == Id::Flame));
        float width = 0.0f, length = 0.0f;
        for (const auto& v : model.body) {
            length = std::max(length, -v.pos.z);
            width = std::max(width, std::abs(v.pos.x));
        }
        for (const auto& v : model.barrels) length = std::max(length, -v.pos.z);
        CHECK(length == doctest::Approx(reach[i]));
        if (id == Id::Rocket) CHECK(width == doctest::Approx(.08f));
        if (id == Id::Flame) CHECK(width == doctest::Approx(.095f));
        if (id == Id::Rotary) CHECK(width == doctest::Approx(.13f));
    }
    const auto table = gen::weaponTable();
    mesh_checks::checkValid(table);
    CHECK(table.front().material == std::uint32_t(Material::FloorBoards));
    CHECK(table.back().material == std::uint32_t(Material::TrimPaint));
}

TEST_CASE("minigun has six muzzles and spins in the local frame of the held weapon") {
    const auto model = gen::weaponParts(Id::Rotary);
    mesh_checks::checkValid(model.barrels, 0.9f);
    constexpr float pi = std::numbers::pi_v<float>;
    for (int i = 0; i < 6; ++i) {
        const float angle = float(i) * pi / 3.0f;
        const glm::vec3 muzzle(.085f * std::cos(angle), .085f * std::sin(angle), -1.17f);
        CHECK(std::any_of(model.barrels.begin(), model.barrels.end(), [&](const Vertex& v) {
            return glm::distance(muzzle, v.pos) < .00001f;
        }));
    }
    const auto hand = glm::rotate(glm::translate(glm::mat4(1), glm::vec3(2, 1, 4)), .7f, glm::vec3(0, 1, 0));
    const weapons::Draw item{Id::Rotary, {}, hand, pi * .5f};
    const auto pose = gen::barrelPose(item);
    CHECK(pose[3] == hand[3]);
    CHECK(glm::distance(pose * glm::vec4(.085f, 0, -1.17f, 1), hand * glm::vec4(0, .085f, -1.17f, 1)) < .00001f);
}

TEST_CASE("military table pickups reach both held weapon views with live spin" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    const People people(plan.seed());
    Play play(plan, &people);
    REQUIRE_FALSE(play.weaponTables().empty());
    const auto centre = play.weaponTables().front().base;
    Camera camera;
    play.spawn({centre.x, centre.z}, 0.0f);
    const auto advance = [&] { play.update({}, {}, 1.0f / 60.0f, camera); };
    for (int i = 0; i < 5000 && !play.settled(); ++i) {
        advance();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(play.settled());
    for (const auto id : {Id::Rocket, Id::Flame, Id::Rotary}) {
        REQUIRE(play.inventory().owns(id));
        play.selectWeapon(5);
        REQUIRE(play.inventory().selected() == id);
        for (const auto view : {CarCamera::View::Behind, CarCamera::View::FirstPerson}) {
            play.setCarView(view);
            play.setAiming(true);
            play.trigger(id == Id::Rotary);
            advance();
            std::vector<weapons::Draw> draws;
            play.weaponDraws(camera, draws, true);
            REQUIRE_FALSE(draws.empty());
            const auto& held = draws.back();
            CHECK(held.id == id);
            if (id == Id::Rotary) CHECK(held.barrel > 0.0f);
            if (view == CarCamera::View::FirstPerson) CHECK(glm::distance(held.at, camera.precisePosition()) < 1.0);
            else CHECK(glm::distance(held.at, glm::dvec3(play.drawnFeet())) < .05);
        }
    }
}
