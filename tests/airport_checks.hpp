#pragma once

#include "gen/airfield.hpp"
#include "map_places.hpp"
#include "road_components.hpp"

#include <doctest.h>

namespace airport_test {

inline void checkHubs(const town::Plan& plan) {
    town::MapPlaces places(plan);
    const auto& fields = plan.airfields();
    town::RoadComponents roads(plan.roads());
    REQUIRE(places.hasLargeAirport);
    REQUIRE(places.hasWidebodyAirport);
    REQUIRE_FALSE(places.largeAirports.empty());
    const auto first = places.largeAirports.front();
    CHECK(places.cycleAirfield(false) == first);
    CHECK(glm::length(fields[first].gate()) < 50000.);
    int localBig = 0, localJet = 0;
    for (auto id : places.largeAirports) {
        const auto& a = fields[id];
        CAPTURE(id);
        CHECK(places.cycleAirfield(false, true) == id);
        CHECK(town::largeAirport(a));
        CHECK(town::closestJetAirport(plan, a.gate() + 8. * a.along, 12.) == &a);
        CHECK_FALSE(town::closestJetAirport(plan, a.gate() + 15. * a.along, 12.));
        if (a.town < 0) continue;
        const auto gate = roads.rootAt(a.gate());
        REQUIRE(gate.has_value());
        if (plan.seed() == 42) CHECK(*gate == roads.root(0));
        CHECK(a.width >= 60.);
        CHECK(glm::length(a.gate()) < 50000.);
        if (!a.widebodyAirport()) {
            ++localJet;
            CHECK(a.length >= 3000.);
            continue;
        }
        ++localBig;
        CHECK(a.length >= 4400.);
        CHECK(gen::widebodyCount(a) >= 2);
        CHECK(gen::heliCount(a) >= 2);
        // Keep the entire footprint inside a level pad. Include enough
        // width for both wings on the straight taxi route to the runway.
        for (int i = 0; i < gen::widebodyCount(a); ++i) {
            const auto stand = a.local(gen::widebodyStand(a, i));
            for (double offset : {-34., 34.}) for (double v = 0.; v <= stand.y + 34.; v += 2.) {
                const auto p = a.at(stand.x + offset, v);
                CHECK(a.paved(p));
                CHECK(plan.island().ground(p) == doctest::Approx(a.height));
            }
        }
        for (int i = 0; i < gen::heliCount(a); ++i)
            CHECK(a.paved(gen::heliStand(a, i), -13.));
        for (const auto& road : plan.roads().roads) {
            for (std::size_t k = 1; k < road.pts.size(); ++k) {
                const auto x = road.pts[k-1], y = road.pts[k];
                if (town::segmentDistance(a.centre, x, y) > a.length * .5 + 50.) continue;
                const int parts = std::max(1, int(std::ceil(glm::distance(x, y) / 8.)));
                for (int n = 0; n <= parts; ++n) {
                    const auto q = a.local(glm::mix(x, y, double(n) / parts));
                    CHECK_FALSE((std::abs(q.x) < a.length * .5 + 20. && std::abs(q.y) < a.width * .5 + 15.));
                }
            }
        }
    }
    CHECK(places.cycleAirfield(false, true) == first);
    CHECK(localBig >= 1);
    CHECK(localJet >= 1);
}

}
