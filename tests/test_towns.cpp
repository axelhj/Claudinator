#include "route.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <cmath>

TEST_CASE("towns: apart on dry gentle land, their neighbourhoods theirs, linked by roads over land") {
    for (const std::uint64_t seed : {42ull, 7ull}) {
        CAPTURE(seed);
        const town::Plan& plan = planOf(seed);
        const auto& towns = plan.towns();
        const auto& hoods = plan.hoods();
        REQUIRE(towns.size() >= 4);  // the home town and at least three more
        CHECK(towns.size() <= std::size_t(town::kTowns) + 1);
        CHECK(towns[0].firstHood == 0);
        for (std::size_t t = 0; t < towns.size(); ++t) {
            CAPTURE(t);
            const town::Town& tw = towns[t];
            REQUIRE(tw.hoods >= 1);
            for (int h = tw.firstHood; h < tw.firstHood + tw.hoods; ++h) CHECK(hoods[std::size_t(h)].town == int(t));
            if (t == 0) continue;
            MESSAGE("town " << t << " at " << int(tw.centre.x) << ", " << int(tw.centre.y) << ": " << tw.hoods << " neighbourhoods, from " << tw.linkedTo);
            const double d = glm::length(tw.centre - grid::kTownCentre);
            CHECK(d >= town::kTownMin);
            CHECK(d <= town::kTownMax);
            CHECK(plan.island().shore(tw.centre) > 300.0);
            for (std::size_t o = 1; o < t; ++o) CHECK(glm::length(tw.centre - towns[o].centre) >= town::kTownSpacing);
            REQUIRE(tw.linkedTo >= 0);
            CHECK(std::size_t(tw.linkedTo) < t);
            // Its route: from the linked town's centre to its own, on dry land all the way.
            REQUIRE(tw.route.size() >= 2);
            CHECK(glm::length(tw.route.front() - towns[std::size_t(tw.linkedTo)].centre) < 1e-6);
            CHECK(glm::length(tw.route.back() - tw.centre) < 1e-6);
            for (std::size_t k = 1; k < tw.route.size(); ++k)
                for (double f = 0.0; f < 1.0; f += 0.1)
                    CHECK(plan.island().shore(glm::mix(tw.route[k - 1], tw.route[k], f)) > 0.0);
        }
        // One road per link: a highway from the home town, an arterial between others.
        int links = 0, highways = 0;
        for (const town::Road& r : plan.roads().roads) {
            if (r.town != -1) continue;
            ++links;
            highways += r.kind == town::RoadKind::Highway;
            CHECK((r.kind == town::RoadKind::Highway || r.kind == town::RoadKind::Arterial));
        }
        int fromHome = 0;
        for (std::size_t t = 1; t < towns.size(); ++t) fromHome += towns[t].linkedTo == 0;
        CHECK(links == int(towns.size()) - 1);
        CHECK(highways == fromHome);
        CHECK(plan.roads().towns.size() == towns.size());
    }
}

TEST_CASE("route over land: round the sea and cliffs, gentle, exactly from a to b") {
    const town::Plan& plan = plan42();
    const auto& island = plan.island();
    const town::Town& t = plan.towns().at(1);
    const glm::dvec2 a = grid::kTownCentre, b = t.centre;
    const auto none = [](glm::dvec2) { return 0.0; };
    const std::vector<glm::dvec2> r = town::routeOverLand(island, a, b, none);
    REQUIRE(r.size() >= 2);
    CHECK(r.front() == a);
    CHECK(r.back() == b);
    double len = 0.0, worst = 0.0;
    for (std::size_t k = 1; k < r.size(); ++k) {
        const double seg = glm::length(r[k] - r[k - 1]);
        len += seg;
        for (double s = 0.0; s + 20.0 <= seg; s += 20.0) {
            const glm::dvec2 p = glm::mix(r[k - 1], r[k], s / seg), q = glm::mix(r[k - 1], r[k], (s + 20.0) / seg);
            CHECK(island.shore(p) > 0.0);
            worst = std::max(worst, std::abs(island.height(q) - island.height(p)) / 20.0);
        }
    }
    MESSAGE("route " << int(len) << " m, straight " << int(glm::length(b - a)) << " m, steepest 20 m " << worst);
    CHECK(len < 2.0 * glm::length(b - a));
    CHECK(worst < 0.2);
    // Deterministic.
    CHECK(town::routeOverLand(island, a, b, none) == r);
    // Into the sea: no way.
    CHECK(town::routeOverLand(island, a, a + island.beachDir() * 6000.0, none).empty());
}
