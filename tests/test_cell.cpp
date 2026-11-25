#include "gen/cell.hpp"

#include <doctest.h>

#include <map>

using namespace gen;

namespace {

grid::Zone zoneOf(const town::Plan& plan, grid::CellCoord c, const Footprint& f) {
    return plan.zoneAt(grid::cellOrigin(c) + glm::dvec2(f.centre()));
}

// A spread of cells from downtown out to the farms.
constexpr grid::CellCoord kCells[] = {{0, 0},  {-1, -1}, {1, -2}, {2, 1},   {-3, 0},
                                      {5, 2},  {-6, -4}, {9, 3},  {-10, 7}, {13, 0}};

}  // namespace

TEST_CASE("cell plans: deterministic, inside the cell, apart, clear of the plaza") {
    const float size = float(grid::kCellSize);
    const town::Plan plan5(5), plan6(6);
    for (const grid::CellCoord c : kCells) {
        CAPTURE(c.x);
        CAPTURE(c.z);
        const std::vector<Placement> plan = planCell(plan5, c), again = planCell(plan5, c);
        REQUIRE(plan.size() == again.size());
        for (std::size_t i = 0; i < plan.size(); ++i) {
            const Footprint& f = plan[i].lot;
            CHECK(plan[i].seed == again[i].seed);
            CHECK(f.min == again[i].lot.min);
            CHECK(f.min.x >= 0.0f);
            CHECK(f.min.y >= 0.0f);
            CHECK(f.max.x <= size);
            CHECK(f.max.y <= size);
            CHECK(f.size().x >= 20.0f);
            CHECK(f.size().y >= 20.0f);
            const glm::dvec2 centre = grid::cellOrigin(c) + glm::dvec2(f.centre());
            CHECK(glm::length(centre - grid::kTownCentre) >= kPlazaRadius);
            for (std::size_t j = 0; j < i; ++j) {  // at least a lot gap between neighbours
                const Footprint& g = plan[j].lot;
                const glm::vec2 gap = glm::max(g.min - f.max, f.min - g.max);
                CHECK(std::max(gap.x, gap.y) >= float(grid::kTileSize) - 1e-3f);
            }
        }
    }
    CHECK(planCell(plan5, {1, 1}).size() != 0);
    CHECK(planCell(plan5, {1, 1})[0].seed != planCell(plan6, {1, 1})[0].seed);
}

TEST_CASE("zones get their building types") {
    std::map<grid::Zone, std::array<int, kBuildingTypes>> count;
    std::map<grid::Zone, int> lots;
    const town::Plan plan(9);
    for (int z = -14; z < 14; z += 1)
        for (int x = -14; x < 14; x += 1)
            for (const Placement& p : planCell(plan, {x, z})) {
                ++count[zoneOf(plan, {x, z}, p.lot)][std::size_t(p.type)];
                ++lots[zoneOf(plan, {x, z}, p.lot)];
            }
    using T = BuildingType;
    const auto share = [&](grid::Zone zone, T t) {
        return float(count[zone][std::size_t(t)]) / float(std::max(lots[zone], 1));
    };
    CHECK(share(grid::Zone::Downtown, T::HighRise) > 0.4f);
    CHECK(share(grid::Zone::Downtown, T::Victorian) == 0.0f);
    CHECK(share(grid::Zone::Office, T::Office) > 0.7f);
    CHECK(share(grid::Zone::Residential, T::Victorian) > 0.8f);
    CHECK(share(grid::Zone::Industrial, T::Warehouse) > 0.8f);
    CHECK(share(grid::Zone::Rural, T::Barn) > 0.5f);
    CHECK(share(grid::Zone::Rural, T::HighRise) == 0.0f);
    // Big downtown blocks: some downtown buildings span a whole 2×2 group of lots.
    int big = 0;
    for (const Placement& p : planCell(plan, {-1, -2})) big += p.lot.size().x > 40.0f;
    CHECK(big > 0);
}

TEST_CASE("cell vertex budget per LOD (52-byte vertices)") {
    constexpr std::size_t kMaxBytes[kLodCount] = {64u << 20, 6u << 20, 3u << 19};
    const town::Plan plan(3);
    for (const grid::CellCoord c : kCells)
        for (int lod = 0; lod < kLodCount; ++lod) {
            CAPTURE(c.x);
            CAPTURE(c.z);
            CAPTURE(lod);
            CHECK(generateCell(plan, c, lod).size() * sizeof(Vertex) <= kMaxBytes[lod]);
        }
}
