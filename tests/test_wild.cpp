#include "gen/forest.hpp"
#include "drainage.hpp"
#include "gen/lake_surface.hpp"
#include "plan.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <cmath>
#include <unordered_set>

TEST_CASE("drainage fills an enclosed basin to its lowest spill and conserves runoff") {
    constexpr std::array<float, 25> height{
        9, 9, 9, 9, 9,
        9, 7, 7, 7, 9,
        9, 7, 1, 3, 2,
        9, 7, 7, 7, 9,
        9, 9, 9, 9, 9,
    };
    const auto basin = town::drainHeightfield({5, 5}, height);
    CHECK(basin.spill[12] == 3.0f);
    CHECK(basin.downstream[12] == 13);
    CHECK(basin.downstream[13] == 14);
    std::size_t discharged = 0;
    for (std::size_t i = 0; i < height.size(); ++i) {
        const auto receiver = basin.downstream[i];
        if (receiver == town::Drainage::kOutlet) discharged += basin.catchment[i];
        else CHECK(basin.spill[receiver] <= basin.spill[i]);
    }
    CHECK(discharged == height.size());
    CHECK(town::drainHeightfield({2, 3}, height).spill.empty());
}

TEST_CASE("seed 42 has a natural upland lake with matching surface and depth queries") {
    const auto& plan = plan42();
    REQUIRE(plan.lake());
    const auto& lake = *plan.lake();
    const auto deepest = std::max_element(lake.depths.begin(), lake.depths.end());
    const auto i = std::size_t(deepest - lake.depths.begin());
    const auto p = lake.origin + glm::dvec2(i % town::Lake::kSide, i / town::Lake::kSide) * town::Lake::kPitch;
    CHECK(plan.lakeDepth(p) == doctest::Approx(*deepest));
    CHECK(*deepest > 4.0f);
    CHECK_FALSE(plan.farmland(p));
    CHECK(gen::forestDensity(plan, p) == 0.0f);
    CHECK(plan.lakeDepth(lake.hi + 1.0) == 0.0);
    const auto cell = grid::cellAt(p.x, p.y);
    const auto origin = grid::cellOrigin(cell);
    std::vector<Vertex> vertices;
    gen::addLakeSurface(vertices, plan, origin, grid::kCellSize);
    REQUIRE_FALSE(vertices.empty());
    for (const auto& v : vertices) {
        CHECK(v.pos.y == lake.surface);
        CHECK(v.uv.x >= 0.0f);
    }
}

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
    // Sample the mainland beyond the planned city footprint and the towns' farm belts.
    int land = 0, wild = 0, heath = 0, forest = 0, farmed = 0;
    for (int j = -35; j <= 35; ++j)
        for (int i = -35; i <= 35; ++i) {
            const glm::dvec2 p = plan.island().mainCentre() + glm::dvec2(i, j) * 1100.0;
            double out = 1e18;  // from the nearest town's roads
            for (const town::RoadNet::Box& b : roads.towns)
                out = std::min(out, glm::length(glm::max(glm::max(b.lo - p, p - b.hi), glm::dvec2(0.0))));
            if (out < 2.0 * town::kFarmBelt || plan.island().shore(p) < 50.0 ||
                plan.metro().district(p) != town::District::Rural ||
                plan.metro().reserveAt(town::layoutAt(p)) != town::ReserveUse::None) continue;
            ++land;
            const town::Land l = plan.land(p);
            if (l.cultivation > 0.5) {
                const auto cell = town::layoutAt(p);
                CHECK(town::settlementDistrict(plan, cell) == town::District::Farmstead);
                CHECK(plan.farmstead(plan.farmAt(town::layoutCentre(cell))));
            }
            wild += l.cultivation <= 0.5;
            heath += l.heath > 0.5;
            forest += gen::forestDensity(plan, p) > 0.5f;
            farmed += plan.farmland(p, false);
        }
    MESSAGE(land, " points: ", heath, " heath, ", forest, " forest");
    REQUIRE(land > 400);
    CHECK(wild > land * .98);
    CHECK(farmed < land * .02);
    CHECK(heath > land / 10);
    CHECK(heath < land * 7 / 10);
    CHECK(forest > land / 6);
}

#include "gen/vegetation.hpp"
#include "rng.hpp"

TEST_CASE("ancient trees: now and then one very tall tree, alone on gentle open country") {
    const town::Plan& plan = planOf(42);
    int found = 0, cells = 0;
    for (int cz = -60; cz <= 60 && found < 6; ++cz)
        for (int cx = -60; cx <= 60 && found < 6; ++cx) {
            Rng a(rng::hash(plan.seed(), 0xA9C1E, cx, cz));  // as addForest
            if (!a.chance(gen::kAncientShare)) continue;
            const glm::dvec2 o = grid::cellOrigin({cx, cz});
            const glm::dvec2 c = o + glm::dvec2(a.uniform(0.15f, 0.85f), a.uniform(0.15f, 0.85f)) * grid::kCellSize;
            if (plan.island().ground(c) < 5.0 || plan.region(c).hood >= 0) continue;
            ++cells;
            const gen::Instances in = gen::plantCell(plan, {cx, cz}, 1);
            for (const gen::InstanceGroup& g : in.groups)
                for (std::uint32_t i = g.first; i < g.first + g.count; ++i) {
                    if (in.data[i].scale < 2.3f) continue;
                    ++found;
                    const glm::dvec2 p = o + glm::dvec2(in.data[i].pos.x, in.data[i].pos.z);
                    CHECK(glm::length(p - c) < 0.01);
                    CHECK(town::slopeAt(plan.island(), p) <= 0.3);
                    CHECK(gen::forestDensity(plan, p) <= 0.15f);
                    for (std::uint32_t j = g.first; j < g.first + g.count; ++j)  // no other tree under it
                        if (j != i) CHECK(glm::length(glm::vec2(in.data[j].pos.x - in.data[i].pos.x, in.data[j].pos.z - in.data[i].pos.z)) > 2.0f);
                }
        }
    MESSAGE(found << " ancient trees in " << cells << " cells tried");
    CHECK(found >= 6);
}

TEST_CASE("fields follow the contour using one invertible parcel grid") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2 p) { return 45.0 + 0.1 * p.x; });
    const auto fixed = town::farm(land, 1, -2);
    const auto nearest = town::farmAt(land, fixed.site);
    REQUIRE(fixed.contour);
    CHECK(std::abs(fixed.u.x) < 0.001);
    CHECK(fixed.u == nearest.u);
    CHECK(fixed.curvature == nearest.curvature);
    for (const glm::dvec2 q : {glm::dvec2(0.5), {-1.0, 3.2}, {2.1, -4.7}}) {
        const auto local = fixed.local(fixed.pos(q.x, q.y));
        CHECK(local.x == doctest::Approx(q.x));
        CHECK(local.y == doctest::Approx(q.y));
    }
}

TEST_CASE("regional land reserves stay open and connect across tiles") {
    const auto& metro = plan42().metro();
    REQUIRE(metro.reserves().size() > 25);
    std::unordered_set<std::uint64_t> seen;
    std::size_t largest = 0, fields = 0, woodland = 0, banks = 0;
    for (const auto& [key, use] : metro.reserves()) {
        CHECK_FALSE(metro.districts().contains(key));
        fields += use == town::ReserveUse::Fields;
        woodland += use == town::ReserveUse::Woodland;
        banks += use == town::ReserveUse::River;
        if (!seen.insert(key).second) continue;
        std::vector<glm::ivec2> queue{{std::int32_t(key >> 32), std::int32_t(key)}};
        for (std::size_t i = 0; i < queue.size(); ++i)
            for (const glm::ivec2 delta : {glm::ivec2(1, 0), {-1, 0}, {0, 1}, {0, -1}}) {
                const auto p = queue[i] + delta;
                if (metro.reserveAt(p) != town::ReserveUse::None && seen.insert(grid::pack(p.x, p.y)).second)
                    queue.push_back(p);
            }
        largest = std::max(largest, queue.size());
    }
    MESSAGE(fields, " field, ", woodland, " woodland and ", banks, " riparian tiles; ",
            largest, " tiles in the largest connected reserve");
    CHECK(fields > 0);
    CHECK(woodland > 0);
    CHECK(banks > 0);
    CHECK(largest >= 12);
}
