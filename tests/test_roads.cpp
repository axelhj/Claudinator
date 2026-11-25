#include "plan.hpp"

#include <doctest.h>

#include <map>
#include <set>

using namespace town;

namespace {

std::pair<long long, long long> key(glm::dvec2 p) {
    return {std::llround(p.x * 100.0), std::llround(p.y * 100.0)};
}

}  // namespace

TEST_CASE("street grids: streets join live nodes inside their neighbourhood") {
    const Plan plan(42);
    REQUIRE(plan.roads().grids.size() >= 4);
    for (const StreetGrid& g : plan.roads().grids) {
        CAPTURE(g.hood);
        int streets = 0;
        for (int j = -g.n; j <= g.n; ++j)
            for (int i = -g.n; i <= g.n; ++i) {
                if (!g.node(i, j)) continue;
                const Region r = plan.region(g.pos(i, j));
                CHECK(r.hood == g.hood);
                CHECK_FALSE(r.green);
                if (g.streetU(i, j)) CHECK(g.node(i + 1, j));
                if (g.streetV(i, j)) CHECK(g.node(i, j + 1));
                streets += g.streetU(i, j) + g.streetV(i, j);
                if (g.hood == 0) CHECK(glm::length(g.pos(i, j)) >= kPlazaClear);
            }
        CHECK(streets >= 4);
        const glm::dvec2 l = g.local(g.pos(2.0, -3.0));
        CHECK(l.x == doctest::Approx(2.0));
        CHECK(l.y == doctest::Approx(-3.0));
    }
}

TEST_CASE("road network: ring round downtown to the shore, everything connected") {
    for (std::uint64_t seed : {1ull, 42ull, 77ull}) {
        CAPTURE(seed);
        const Plan plan(seed);
        const Road& ring = plan.roads().roads.at(0);
        CHECK(ring.kind == RoadKind::Ring);
        for (std::size_t i = 1; i + 1 < ring.pts.size(); ++i)
            CHECK(glm::length(ring.pts[i]) == doctest::Approx(kRingRadius));
        CHECK(plan.island().shore(ring.pts.front()) < 110.0);
        CHECK(plan.island().shore(ring.pts.back()) < 110.0);

        // Flood fill over segment end points (exactly shared by construction).
        std::map<std::pair<long long, long long>, std::vector<std::pair<long long, long long>>> adj;
        for (const Segment& s : segments(plan.roads())) {
            adj[key(s.a)].push_back(key(s.b));
            adj[key(s.b)].push_back(key(s.a));
        }
        std::set<std::pair<long long, long long>> seen{key(ring.pts[5])};
        std::vector<std::pair<long long, long long>> todo{key(ring.pts[5])};
        while (!todo.empty()) {
            const auto k = todo.back();
            todo.pop_back();
            for (const auto& n : adj[k])
                if (seen.insert(n).second) todo.push_back(n);
        }
        CHECK(seen.size() == adj.size());
        CHECK(plan.roads().grids.size() >= 4);
    }
}
