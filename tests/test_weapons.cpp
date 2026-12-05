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

TEST_CASE("seeded pickups offer all weapons with special weapons on military aprons") {
    const auto& plan = plan42();
    const auto a = weapons::pickups(plan), b = weapons::pickups(plan);
    REQUIRE(a.size() == b.size());
    REQUIRE(a.size() >= 6);
    CHECK(glm::length(glm::dvec2(a.front().at.x, a.front().at.z) - grid::kTownCentre) == doctest::Approx(18.0));
    std::array<bool, weapons::kCount> found{};
    for (std::size_t i = 0; i < a.size(); ++i) {
        CHECK(a[i].id == b[i].id);
        CHECK(a[i].at == b[i].at);
        found[std::size_t(a[i].id)] = true;
        if (weapons::spec(a[i].id).group < 5) continue;
        const glm::dvec2 at(a[i].at.x, a[i].at.z);
        CHECK(std::any_of(plan.airfields().begin(), plan.airfields().end(),
                          [&](const auto& field) { return field.military && field.paved(at); }));
    }
    for (int i = int(Id::HeavyPistol); i < weapons::kCount; ++i) CHECK(found[std::size_t(i)]);
}

TEST_CASE("starter tables have a reachable place for every collectible weapon") {
    const auto site = weapons::starter(plan42());
    REQUIRE(site);
    std::vector<weapons::Pickup> pickups;
    weapons::addStarterPickups(pickups, *site);
    REQUIRE(pickups.size() == weapons::kCount);
    std::array<bool, weapons::kCount> seen{};
    for (std::size_t i = 0; i < pickups.size(); ++i) {
        const auto& pickup = pickups[i];
        REQUIRE(pickup.tableYaw);
        auto& got = seen[std::size_t(pickup.id)];
        CHECK_FALSE(got);
        got = true;
        const auto local = pickup.at - site->tables[i / 4].base;
        CHECK(local.y >= weapons::kTableTop);
        CHECK(glm::length(glm::dvec2(local.x, local.z)) < 1.4);
        CHECK(glm::distance(site->spawn, glm::dvec2(pickup.at.x, pickup.at.z)) < 7.0);
    }
}
