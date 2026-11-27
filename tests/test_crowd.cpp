#include "crowd/sidewalks.hpp"

#include <doctest.h>

namespace {

const town::Plan& plan42() {
    static const town::Plan plan(42);
    return plan;
}
const traffic::Lanes& walks42() {
    static const traffic::Lanes g = crowd::buildSidewalks(plan42());
    return g;
}

}  // namespace

TEST_CASE("sidewalks: walkways on the sidewalks, joined round corners and over crossings") {
    const traffic::Lanes& g = walks42();
    REQUIRE(g.lanes.size() > 400);
    int ways = 0, stuck = 0, crossings = 0;
    for (const traffic::Lane& l : g.lanes) {
        REQUIRE(l.pts.size() >= 2);
        if (l.link) {
            crossings += l.crossing;
            CHECK(l.length() < 31.0);
            continue;
        }
        ++ways;
        stuck += l.next.empty();
    }
    MESSAGE(ways, " walkways, ", g.lanes.size() - std::size_t(ways), " links, ", crossings, " crossings, ", stuck, " stuck");
    CHECK(crossings > 50);
    CHECK(stuck < ways / 50);  // nearly every walkway leads on

    // A walkway's middle is a sidewalk's middle: kerb + half the sidewalk from its road.
    const std::vector<town::Road>& roads = plan42().roads().roads;
    int checked = 0;
    for (std::size_t i = 0; i < g.lanes.size() && checked < 200; ++i) {
        const traffic::Lane& l = g.lanes[i];
        if (l.link || l.length() < 20.0) continue;
        const glm::dvec2 p = l.point(l.length() * 0.5);
        double best = 1e18, want = 0.0;
        for (const town::Road& r : roads)
            for (std::size_t k = 1; k < r.pts.size(); ++k) {
                const glm::dvec2 a = r.pts[k - 1], ab = r.pts[k] - a;
                const double t = glm::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0, 1.0);
                const double d = glm::length(a + ab * t - p);
                if (d < best) best = d, want = r.width * 0.5 + r.sidewalk * 0.5;
            }
        CHECK(best == doctest::Approx(want).epsilon(0.15));
        ++checked;
    }
    CHECK(checked > 100);
}
