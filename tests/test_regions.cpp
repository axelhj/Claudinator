#include "crowd/sidewalks.hpp"
#include "gen/cell.hpp"
#include "plan.hpp"
#include "world.hpp"

#include <doctest.h>

TEST_CASE("region catalogue: deterministic local frames and wide separation") {
    const auto regions = town::catalogue(42);
    const auto repeat = town::catalogue(42);
    CHECK(regions.front().home());
    CHECK(regions.front().origin == glm::dvec2(0.0));
    CHECK(regions.front().bounds.half() == glm::dvec2(grid::kWorldHalf));
    CHECK(regions[1].population == 12000000);
    CHECK(regions[1].origin != town::catalogue(7)[1].origin);
    for (unsigned i = 0; i < regions.size(); ++i) {
        const auto& r = regions[i];
        CAPTURE(i);
        CHECK(r.id == i);
        CHECK(r.worldSeed == 42);
        CHECK(r.origin == repeat[i].origin);
        CHECK(r.terrainSeed == repeat[i].terrainSeed);
        CHECK(r.bounds.halfCells == repeat[i].bounds.halfCells);
        CHECK(r.population == repeat[i].population);
        const glm::dvec2 size = r.bounds.half() * 2.0;
        CHECK(size.x >= 100000.0);
        CHECK(size.y >= 100000.0);
        CHECK(size.x <= 1000000.0);
        CHECK(size.y <= 1000000.0);
        const glm::dvec2 local(-37516.5, 10617.25);
        CHECK(glm::distance(r.toLocal(r.toWorld(local)), local) < 1e-8);
        double nearest = 1e10;
        for (unsigned j = 0; j < regions.size(); ++j)
            if (i != j) nearest = std::min(nearest, glm::distance(r.origin, regions[j].origin));
        CHECK(nearest > 6500000.0);
        CHECK(nearest < 11500000.0);
    }
}

TEST_CASE("active region: local towns on dry land, roads only to close neighbours") {
    const town::RegionFrame frame = town::catalogue(42)[1];
    const town::Plan plan(frame);
    CHECK(plan.seed() == frame.terrainSeed);
    CHECK(plan.bounds().halfCells == frame.bounds.halfCells);
    CHECK(plan.island().shore({0, 0}) > 0.0);
    const auto& towns = plan.towns();
    REQUIRE(towns.size() > 5);
    REQUIRE(towns.front().population == 12000000);
    bool city = false, town = false, village = false, linked = false, unlinked = false;
    for (std::size_t i = 1; i < towns.size(); ++i) {
        const auto& place = towns[i];
        city |= place.city;
        village |= place.village;
        town |= !place.city && !place.village;
        const auto cell = grid::cellAt(place.centre.x, place.centre.y);
        CHECK(plan.bounds().contains(cell));
        CHECK(plan.island().shore(place.centre) > 0.0);
        CHECK(place.population > 0);
        CHECK(place.population < towns.front().population);
        if (place.linkedTo >= 0) {
            linked = true;
            REQUIRE(std::size_t(place.linkedTo) < i);
            const auto& neighbour = towns[std::size_t(place.linkedTo)];
            const double distance = glm::distance(neighbour.centre, place.centre);
            CHECK(distance <= town::kRegionalRoadReach);
            CHECK_FALSE(place.route.empty());
            for (std::size_t j = 0; j < i; ++j)
                if (towns[j].far == place.far)
                    CHECK(distance <= glm::distance(towns[j].centre, place.centre) + 1e-6);
        } else {
            unlinked = true;
            CHECK(place.route.empty());
        }
    }
    CHECK((city && town && village && linked && unlinked));
    const auto& metro = plan.metro();
    REQUIRE(metro.metros().size() > 1);
    const auto& primary = metro.metros().front();
    CHECK(primary.population == 12000000);
    CHECK(primary.radius >= 30000.0);
    CHECK(metro.district(primary.centre) == town::District::Downtown);
    std::array<int, std::size_t(town::District::Count)> uses{};
    for (const auto& entry : metro.districts())
        if (entry.second.metro == 0) ++uses[std::size_t(entry.second.use)];
    CHECK(uses[std::size_t(town::District::Suburb)] * town::kLayoutSize * town::kLayoutSize / 1e6 > 2000.0);
    for (int i = 1; i < int(town::District::Count); ++i) CHECK(uses[std::size_t(i)] > 0);
    std::array<int, 3> roads{};
    for (const auto& road : metro.roads())
        if (road.metro == 0) {
            CHECK(plan.island().shore(road.a) > 0.0);
            CHECK(plan.island().shore(road.b) > 0.0);
            if (road.kind == town::MetroRoadKind::Arterial)
                CHECK(std::abs(glm::distance(road.a, road.b) - town::kArterialPitch) < 200.0);
            ++roads[std::size_t(road.kind)];
        }
    CHECK(roads[0] > 600);
    CHECK(roads[1] >= 6);
    CHECK(roads[2] > 50);
    const auto core = town::layoutAt(primary.centre);
    const auto a = plan.layout(core);
    const auto b = plan.layout(core + glm::ivec2(1, 0));
    REQUIRE(a);
    REQUIRE(b);
    CHECK(plan.layout(core) == a);
    CHECK(a != b);
    CHECK(a->hoods.size() > 5);
    REQUIRE(a->plots.size() > 50);
    CHECK(b->plots.size() > 50);
    for (const auto& plot : a->plots) CHECK(town::layoutAt(plot.centre) == core);
    const auto lo = glm::dvec2(core) * town::kLayoutSize;
    const auto query = plan.roadsNear(lo, lo + town::kLayoutSize);
    const auto lanes = traffic::buildLanes(plan, &query);
    const auto walks = crowd::buildSidewalks(plan, &query);
    CHECK(lanes.lanes.size() > 20);
    CHECK(walks.lanes.size() > 20);
    const auto groundCell = grid::cellAt(a->plots.front().centre.x, a->plots.front().centre.y);
    const auto view = plan.plotsAt(groundCell);
    CHECK(view.tile == a);
    CHECK(!gen::planCell(plan, groundCell).empty());
    const grid::CellCoord edge{frame.bounds.halfCells.x - 1, -frame.bounds.halfCells.y};
    CHECK(frame.bounds.contains(edge));
    CHECK_FALSE(grid::inWorld(edge));
    CHECK(grid::key(edge) != grid::key({-edge.x, edge.z}));
    CHECK_FALSE(frame.bounds.contains({edge.x + 1, edge.z}));
    CHECK_FALSE(world::farTiles(grid::cellOrigin(edge), frame.bounds).empty());
}
