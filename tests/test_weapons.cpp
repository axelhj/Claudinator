#include "anim/knife_pose.hpp"
#include "shared_plan.hpp"
#include "weapons.hpp"

#include <doctest.h>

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
