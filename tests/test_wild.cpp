#include "gen/forest.hpp"
#include "drainage.hpp"
#include "metro_land.hpp"
#include "gen/lake_surface.hpp"
#include "plan.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <cmath>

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

TEST_CASE("wild land: farmed round the town, wild (forest and heath) beyond" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
    const town::RoadNet& roads = plan.roads();
                                                              
    REQUIRE(roads.towns.size() == plan.towns().size());
    for (const town::RoadNet::Box& b : roads.towns)
        for (int j = 0; j <= 8; ++j)
            for (int i = 0; i <= 8; ++i) {
                const glm::dvec2 p = glm::mix(b.lo, b.hi, glm::dvec2(i, j) / 8.0);
                CHECK(plan.land(p).cultivation == 1.0);
                CHECK(plan.land(p).heath == 0.0);
            }
                                                                                       
    int land = 0, wild = 0, heath = 0, forest = 0, farmed = 0;
    for (int j = -35; j <= 35; ++j)
        for (int i = -35; i <= 35; ++i) {
            const glm::dvec2 p = plan.island().mainCentre() + glm::dvec2(i, j) * 1100.0;
            double out = 1e18;                                  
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

TEST_CASE("ancient trees: now and then one very tall tree, alone on gentle open country" * doctest::test_suite("full")) {
    const town::Plan& plan = planOf(42);
    int found = 0, cells = 0;
    for (int cz = -60; cz <= 60 && found < 6; ++cz)
        for (int cx = -60; cx <= 60 && found < 6; ++cx) {
            Rng a(rng::hash(plan.seed(), 0xA9C1E, cx, cz));                 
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
                    for (std::uint32_t j = g.first; j < g.first + g.count; ++j)                           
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

TEST_CASE("regional land reserves exclude built districts" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    const auto& metro = plan.metro();
    REQUIRE_FALSE(metro.reserves().empty());
    for (const auto& [key, use] : metro.reserves()) {
        const glm::ivec2 cell{std::int32_t(key >> 32), std::int32_t(key)};
        CAPTURE(cell.x);
        CAPTURE(cell.y);
        CHECK(use != town::ReserveUse::None);
        CHECK(metro.reserveAt(cell) == use);
        CHECK_FALSE(metro.districts().contains(key));
        CHECK(town::settlementDistrict(plan, cell) == town::District::Rural);
    }
}

TEST_CASE("open-land corridors remain continuous and protect river banks") {
    terrain::Island land(42);
    land.setWatershed(terrain::buildWatershed(land));
    const town::Metro metro{0, 100000, land.mainCentre(), 4000.0, {}, {}};
    const auto axis = land.beachDir();
    const glm::dvec2 normal(-axis.y, axis.x);
    bool fields = false, woods = false;
    for (int i = -20; i <= 20; ++i) {
        const double along = metro.radius * i / 20.0;
        const double bend = metro.radius * (0.32 + 0.095 * std::sin(2.4 * along / metro.radius));
        const auto p = metro.centre + axis * along + normal * bend;
        const auto use = town::reserveUse(land, metro, p, 0.0, 0.0);
        CHECK(use != town::ReserveUse::None);
        fields = fields || use == town::ReserveUse::Fields;
        woods = woods || use == town::ReserveUse::Woodland;
    }
    CHECK(fields);
    CHECK(woods);
    REQUIRE_FALSE(land.watershed().reaches().empty());
    const auto& reach = land.watershed().reaches().front();
    const auto midpoint = (reach.from.position + reach.to.position) * 0.5;
    const town::Metro remote{0, 100000, midpoint - normal * 1e6, 4000.0, {}, {}};
    CHECK(town::reserveUse(land, remote, midpoint, 0.0, 0.0) == town::ReserveUse::River);
}
