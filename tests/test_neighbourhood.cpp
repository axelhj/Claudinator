#include "plan.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <cmath>

using namespace town;

TEST_CASE("neighbourhoods: downtown first, apart, on dry gentle land, 15° frames") {
    for (std::uint64_t seed : {1ull, 42ull, 77ull}) {
        CAPTURE(seed);
        // The neighbourhoods alone (a whole plan builds roads and plots too).
        const terrain::Island island(seed);
        const std::vector<Neighbourhood> hoods = placeNeighbourhoods(island), again = placeNeighbourhoods(island);
        REQUIRE(hoods.size() == again.size());
        CHECK(hoods.size() >= 5);
        CHECK(hoods[0].zone == grid::Zone::Downtown);
        CHECK(hoods[0].centre == grid::kTownCentre);
        int residential = 0, suburbs = 0;
        for (std::size_t i = 0; i < hoods.size(); ++i) {
            CHECK(hoods[i].centre == again[i].centre);
            CHECK(hoods[i].zone != grid::Zone::Rural);
            residential += hoods[i].zone == grid::Zone::Residential;
            const double steps = hoods[i].angle / (3.14159265358979323846 / 12.0);
            CHECK(std::abs(steps - std::round(steps)) < 1e-9);
            if (i == 0) continue;
            if (hoods[i].suburb) {  // past downtown, apart from each other, on left-over land
                ++suburbs;
                CHECK(hoods[i].zone == grid::Zone::Residential);
                CHECK(island.shore(hoods[i].centre) > 200.0);
                CHECK(regionAt(island, hoods, hoods[i].centre).hood == int(i));
                const double out = glm::length(hoods[i].centre - grid::kTownCentre);
                CHECK(out > kRingMinRadius + kPastRing);
                CHECK(out < kRingMaxRadius + kPastRing + kSuburbOut + 1.0);
                for (std::size_t j = 0; j < i; ++j)
                    if (hoods[j].suburb) CHECK(glm::length(hoods[i].centre - hoods[j].centre) >= kSuburbSpacing);
                continue;
            }
            CHECK(!suburbs);  // suburbs come last
            CHECK(island.shore(hoods[i].centre) > 300.0);
            for (std::size_t j = 0; j < i; ++j)
                CHECK(glm::length(hoods[i].centre - hoods[j].centre) >= (j == 0 ? kDowntownSpacing : kHoodSpacing));
        }
        CHECK(residential >= 2);
        CHECK(suburbs >= 2);
    }
}

TEST_CASE("regions: centres own themselves, borders and the beach are green") {
    const town::Plan& plan = plan42();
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

TEST_CASE("farms: nearest site owns a point, field grid round the farmyard") {
    const town::Plan& plan = plan42();
    for (const glm::dvec2 p : {glm::dvec2(-1144.0, 1416.0), glm::dvec2(2500.0, -900.0), glm::dvec2(-30.0, 4000.0)}) {
        const Farm f = plan.farmAt(p);
        CHECK(f == plan.farmAt(p));
        for (int j = f.j - 1; j <= f.j + 1; ++j)
            for (int i = f.i - 1; i <= f.i + 1; ++i)
                CHECK(glm::length(p - f.site) <= glm::length(p - farm(plan.seed(), i, j).site) + 1e-9);
        CHECK(f.fieldOf(f.site) == glm::ivec2(0));
        CHECK(cropOf(f, {0, 0}) == Crop::Pasture);
        const glm::dvec2 l = f.local(f.pos(2.0, -1.0));
        CHECK(l.x == doctest::Approx(2.0));
        CHECK(l.y == doctest::Approx(-1.0));
        CHECK(cropOf(f, {3, 2}) == cropOf(farm(plan.seed(), f.i, f.j), {3, 2}));
    }
    // Downtown and the sea are never farmland; the countryside between towns is.
    CHECK_FALSE(plan.farmland(grid::kTownCentre));
    CHECK_FALSE(plan.farmland({7000.0, 7000.0}));
    int farmland = 0;
    for (double z = -3000.0; z <= 3000.0; z += 250.0)
        for (double x = -3000.0; x <= 3000.0; x += 250.0) farmland += plan.farmland({x, z});
    CHECK(farmland > 20);
}
