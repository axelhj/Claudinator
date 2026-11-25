#include "plan.hpp"

#include <doctest.h>

#include <cmath>

using namespace town;

TEST_CASE("neighbourhoods: downtown first, apart, on dry gentle land, 15° frames") {
    for (std::uint64_t seed : {1ull, 42ull, 77ull}) {
        CAPTURE(seed);
        const Plan plan(seed), again(seed);
        const auto& hoods = plan.hoods();
        REQUIRE(hoods.size() == again.hoods().size());
        CHECK(hoods.size() >= 5);
        CHECK(hoods[0].zone == grid::Zone::Downtown);
        CHECK(hoods[0].centre == grid::kTownCentre);
        int residential = 0;
        for (std::size_t i = 0; i < hoods.size(); ++i) {
            CHECK(hoods[i].centre == again.hoods()[i].centre);
            CHECK(hoods[i].zone != grid::Zone::Rural);
            residential += hoods[i].zone == grid::Zone::Residential;
            const double steps = hoods[i].angle / (3.14159265358979323846 / 12.0);
            CHECK(std::abs(steps - std::round(steps)) < 1e-9);
            if (i == 0) continue;
            CHECK(plan.island().shore(hoods[i].centre) > 300.0);
            for (std::size_t j = 0; j < i; ++j)
                CHECK(glm::length(hoods[i].centre - hoods[j].centre) >= kHoodSpacing);
        }
        CHECK(residential >= 2);
    }
}

TEST_CASE("regions: centres own themselves, borders and the beach are green") {
    const Plan plan(42);
    const auto& hoods = plan.hoods();
    for (std::size_t i = 0; i < hoods.size(); ++i) {
        const Region r = plan.region(hoods[i].centre + glm::dvec2(20.0, 10.0));
        CHECK(r.hood == int(i));
        CHECK_FALSE(r.green);
    }
    CHECK(plan.zoneAt(grid::kTownCentre) == grid::Zone::Downtown);
    // Walking from downtown to the sea crosses a greenbelt before the water.
    const glm::dvec2 beach = plan.island().beachDir();
    bool green = false;
    for (double d = 0.0; plan.island().shore(beach * d) > 0.0; d += 4.0)
        green = green || plan.region(beach * d).green;
    CHECK(green);
    // The border between downtown and its nearest neighbour is green.
    const glm::dvec2 mid = (hoods[0].centre + hoods[1].centre) * 0.5;
    const Region r = hoodAt(plan.island(), hoods, mid);
    CHECK((r.green || r.hood < 0));
    // Far out at sea and on the peaks nothing is a neighbourhood.
    CHECK(plan.zoneAt({7000.0, 7000.0}) == grid::Zone::Rural);
}
