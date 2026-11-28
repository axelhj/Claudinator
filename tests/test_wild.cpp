#include "gen/forest.hpp"
#include "plan.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <cmath>

TEST_CASE("wild land: farmed round the town, wild (forest and heath) beyond") {
    const town::Plan& plan = plan42();
    const town::RoadNet& roads = plan.roads();
    // Inside each town's road bounds every point is farmable.
    REQUIRE(roads.towns.size() == plan.towns().size());
    for (const town::RoadNet::Box& b : roads.towns)
        for (int j = 0; j <= 8; ++j)
            for (int i = 0; i <= 8; ++i) {
                const glm::dvec2 p = glm::mix(b.lo, b.hi, glm::dvec2(i, j) / 8.0);
                CHECK(plan.land(p).cultivation == 1.0);
                CHECK(plan.land(p).heath == 0.0);
            }
    // Far out on the mainland: mostly wild, some of it heath, much of it forest.
    int land = 0, wild = 0, heath = 0, forest = 0, farmed = 0;
    for (int j = -20; j <= 20; ++j)
        for (int i = -20; i <= 20; ++i) {
            const glm::dvec2 p = plan.island().mainCentre() + glm::dvec2(i, j) * 1100.0;
            double out = 1e18;  // from the nearest town's roads
            for (const town::RoadNet::Box& b : roads.towns)
                out = std::min(out, glm::length(glm::max(glm::max(b.lo - p, p - b.hi), glm::dvec2(0.0))));
            if (out < 2.0 * town::kFarmBelt || plan.island().shore(p) < 50.0) continue;
            ++land;
            const town::Land l = plan.land(p);
            CHECK(l.cultivation <= 0.5);
            wild += l.cultivation <= 0.5;
            heath += l.heath > 0.5;
            forest += gen::forestDensity(plan, p) > 0.5f;
            farmed += plan.farmland(p, false);
        }
    MESSAGE(land, " points: ", heath, " heath, ", forest, " forest");
    REQUIRE(land > 400);
    CHECK(wild == land);
    CHECK(farmed == 0);
    CHECK(heath > land / 10);
    CHECK(heath < land * 7 / 10);
    CHECK(forest > land / 5);
}
