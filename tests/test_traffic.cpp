#include "gen/cell.hpp"
#include "gen/parking.hpp"
#include "traffic/lanes.hpp"

#include <doctest.h>

#include <chrono>

namespace {

const town::Plan& plan42() {
    static const town::Plan plan(42);
    return plan;
}
const traffic::Lanes& lanes42() {
    static const traffic::Lanes lanes = traffic::buildLanes(plan42());
    return lanes;
}

double distanceToLane(const traffic::Lane& l, glm::dvec2 p) {
    double best = 1e18;
    for (std::size_t i = 1; i < l.pts.size(); ++i) {
        const glm::dvec2 a = l.pts[i - 1], ab = l.pts[i] - a;
        const double t = glm::dot(ab, ab) > 0.0 ? glm::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0, 1.0) : 0.0;
        best = std::min(best, glm::length(a + ab * t - p));
    }
    return best;
}

}  // namespace

TEST_CASE("lanes: a lane each way per road stretch, right of the centre, joined by links") {
    const auto t0 = std::chrono::steady_clock::now();
    const traffic::Lanes& g = lanes42();
    MESSAGE("lanes built in ", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), " s");
    REQUIRE(g.lanes.size() > 200);
    int roadLanes = 0, stuck = 0;
    for (std::size_t i = 0; i < g.lanes.size(); ++i) {
        const traffic::Lane& l = g.lanes[i];
        REQUIRE(l.pts.size() >= 2);
        CHECK(l.length() > 0.0);
        if (l.link) {  // a link joins the end of one lane to the start of the next
            REQUIRE(l.next.size() == 1);
            CHECK(glm::length(l.pts.back() - g.lanes[std::size_t(l.next[0])].pts.front()) < 1e-6);
            continue;
        }
        ++roadLanes;
        if (l.next.empty()) ++stuck;
        for (const int n : l.next) CHECK(glm::length(g.lanes[std::size_t(n)].pts.front() - l.pts.back()) < 1e-6);
    }
    CHECK(stuck == 0);  // every lane goes on (dead ends turn round)

    // Lanes come in pairs per stretch (this way, that way): each has the other on its left.
    for (int i = 0; i + 1 < roadLanes; i += 2) {
        const traffic::Lane &a = g.lanes[std::size_t(i)], &b = g.lanes[std::size_t(i) + 1];
        const double s = a.length() * 0.5;
        const glm::dvec2 d = a.dir(s), right(-d.y, d.x);
        CHECK(glm::dot(b.point(b.length() * 0.5) - a.point(s), right) < 0.0);
    }
}

TEST_CASE("lanes: clear of the cars parked at the kerb; nearest finds the way") {
    const town::Plan& plan = plan42();
    const traffic::Lanes& g = lanes42();
    int checked = 0;
    for (const grid::CellCoord cell : {grid::CellCoord{1, 0}, grid::CellCoord{-2, 1}, grid::CellCoord{0, -2}}) {
        const glm::dvec2 o = grid::cellOrigin(cell);
        for (const gen::Plant& car : gen::parkCars(plan, cell, gen::planCell(plan, cell))) {
            const glm::dvec2 p(o.x + car.pos.x, o.y + car.pos.z);
            double nearestLane = 1e18;
            for (const traffic::Lane& l : g.lanes)
                if (!l.link) nearestLane = std::min(nearestLane, distanceToLane(l, p));
            if (nearestLane > 10.0) continue;  // a driveway or yard, not the kerb
            CHECK(nearestLane > 1.7);  // half a parked car + half a passing one
            ++checked;
        }
    }
    CHECK(checked > 10);

    const traffic::Lane& l = g.lanes[10];
    const glm::dvec2 p = l.point(l.length() * 0.5);
    double s = 0.0;
    CHECK(g.nearest(p + glm::dvec2(0.3, 0.2), l.dir(l.length() * 0.5), 5.0, s) == 10);
    CHECK(s == doctest::Approx(l.length() * 0.5).epsilon(0.05));
}
