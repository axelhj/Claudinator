#include "gen/cell.hpp"

#include "gen/road_mesh.hpp"
#include "gen/terrain_mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>

namespace gen {
namespace {

constexpr float kTile = static_cast<float>(grid::kTileSize);

// Per zone: chance a lot is built, chance a 2×2 group is one building, type weights.
struct Mix {
    float build, merge;
    std::array<float, kBuildingTypes> weight;  // Office, HighRise, Victorian, Barn, Warehouse
};
constexpr std::array<Mix, 5> kMixes{{
    {0.95f, 0.70f, {0.35f, 0.65f, 0.0f, 0.0f, 0.0f}},    // Downtown
    {0.85f, 0.15f, {0.85f, 0.10f, 0.05f, 0.0f, 0.0f}},   // Office
    {0.80f, 0.00f, {0.04f, 0.0f, 0.90f, 0.06f, 0.0f}},   // Residential
    {0.70f, 0.40f, {0.10f, 0.0f, 0.0f, 0.0f, 0.90f}},    // Industrial
    {0.10f, 0.00f, {0.0f, 0.0f, 0.30f, 0.70f, 0.0f}},    // Rural
}};

const Mix& mixAt(const town::Plan& plan, grid::CellCoord cell, glm::vec2 local) {
    return kMixes[std::size_t(plan.zoneAt(grid::cellOrigin(cell) + glm::dvec2(local)))];
}

bool onGreen(const town::Plan& plan, grid::CellCoord cell, glm::vec2 local) {
    return plan.region(grid::cellOrigin(cell) + glm::dvec2(local)).green;
}

bool inPlaza(grid::CellCoord cell, glm::vec2 local) {
    const glm::dvec2 p = grid::cellOrigin(cell) + glm::dvec2(local);
    return glm::length(p - grid::kTownCentre) < kPlazaRadius;
}

BuildingType pickType(Rng& r, const Mix& mix) {
    float total = 0.0f;
    for (float w : mix.weight) total += w;
    float u = r.uniform() * total;
    for (int t = 0; t < kBuildingTypes; ++t) {
        u -= mix.weight[std::size_t(t)];
        if (u < 0.0f) return BuildingType(t);
    }
    return BuildingType::Office;
}

// Lot (lx, lz) covers tiles [4lx + 1, 4lx + 4) × [4lz + 1, 4lz + 4) of the cell.
Footprint lotFootprint(int lx, int lz, int span) {
    const glm::vec2 mn = glm::vec2(lx * kLotPitch + 1, lz * kLotPitch + 1) * kTile;
    return {mn, mn + glm::vec2(float(span * kLotPitch - 1) * kTile)};
}

// Ground at the cell's tile corners (= its LOD0 terrain vertices), (kCellTiles + 1)² of them.
struct CornerHeights {
    std::array<float, (grid::kCellTiles + 1) * (grid::kCellTiles + 1)> h;
    float at(int x, int z) const { return h[std::size_t(z * (grid::kCellTiles + 1) + x)]; }
};

CornerHeights cornerHeights(const terrain::Island& island, grid::CellCoord cell) {
    CornerHeights c{};
    const glm::dvec2 o = grid::cellOrigin(cell);
    for (int z = 0; z <= grid::kCellTiles; ++z)
        for (int x = 0; x <= grid::kCellTiles; ++x)
            c.h[std::size_t(z * (grid::kCellTiles + 1) + x)] =
                float(island.ground(o + glm::dvec2(x, z) * grid::kTileSize));
    return c;
}

// Fills the placement's pad from the lot; false if the ground there can't take a building.
bool fitPad(const CornerHeights& c, Placement& p) {
    const glm::ivec2 mn(glm::floor(p.lot.min / kTile)), mx(glm::ceil(p.lot.max / kTile));
    float lo = 1e9f, hi = -1e9f;
    for (int z = mn.y; z <= mx.y; ++z)
        for (int x = mn.x; x <= mx.x; ++x) {
            lo = std::min(lo, c.at(x, z));
            hi = std::max(hi, c.at(x, z));
        }
    if (lo < kMinPadGround || hi - lo > kMaxPadDrop) return false;
    p.pad = {glm::vec2(mn) * kTile, glm::vec2(mx) * kTile};
    p.base = hi + 0.08f;
    p.footing = lo - 0.5f;
    return true;
}

// Foundation skirt: stone-coloured walls round the outline of the building's ground-level
// vertices [first, end) (still at y ~ 0), from p.footing up to p.base. The terrain around the
// building stays as it is; only the building's own base shows where the ground falls away.
void addFoundation(std::vector<Vertex>& v, std::size_t first, const Placement& p) {
    glm::vec2 mn(1e9f), mx(-1e9f);
    for (std::size_t i = first; i < v.size(); ++i)
        if (v[i].pos.y <= 0.3f) {
            mn = glm::min(mn, glm::vec2(v[i].pos.x, v[i].pos.z));
            mx = glm::max(mx, glm::vec2(v[i].pos.x, v[i].pos.z));
        }
    if (mn.x > mx.x) return;
    const glm::vec2 c = (mn + mx) * 0.5f, h = (mx - mn) * 0.5f;
    const float hh = (p.base - p.footing) * 0.5f, y = p.footing + hh;
    const Surface side{Material::Concrete, {0.72f, 0.68f, 0.62f}};
    addQuad(v, {mx.x, y, c.y}, {0, hh, 0}, {0, 0, h.y}, side);  // +x
    addQuad(v, {mn.x, y, c.y}, {0, 0, h.y}, {0, hh, 0}, side);  // -x
    addQuad(v, {c.x, y, mx.y}, {h.x, 0, 0}, {0, hh, 0}, side);  // +z
    addQuad(v, {c.x, y, mn.y}, {0, hh, 0}, {h.x, 0, 0}, side);  // -z
}

}  // namespace

std::vector<Placement> planCell(std::uint64_t seed, grid::CellCoord cell) {
    return planCell(town::Plan(seed), cell);
}

std::vector<Placement> planCell(const town::Plan& plan, grid::CellCoord cell) {
    const std::uint64_t seed = plan.seed();
    const CornerHeights corners = cornerHeights(plan.island(), cell);
    std::vector<Placement> out;
    const auto place = [&](Placement p) {
        if (!onGreen(plan, cell, p.lot.centre()) && fitPad(corners, p)) out.push_back(p);
    };
    for (int gz = 0; gz < kLotsPerSide; gz += 2)
        for (int gx = 0; gx < kLotsPerSide; gx += 2) {
            // One building on the whole group? Not if any of its lots is in the plaza.
            const Footprint group = lotFootprint(gx, gz, 2);
            Rng g(rng::hash(seed, cell.x, cell.z, 1000 + gz * kLotsPerSide + gx));
            bool merge = g.chance(mixAt(plan, cell, group.centre()).merge);
            for (int i = 0; i < 4; ++i)
                merge = merge && !inPlaza(cell, lotFootprint(gx + i % 2, gz + i / 2, 1).centre());
            const BuildingType groupType = pickType(g, mixAt(plan, cell, group.centre()));
            const int groupFront = int(g.below(4));
            const std::uint64_t groupSeed = g.next();
            if (merge) {
                // Big buildings stand back from the group edge a little.
                const Footprint lot = group.inset(g.uniform(1.0f, 6.0f));
                place({groupType, lot, groupFront, groupSeed, {}, 0.0f, 0.0f});
                continue;
            }
            for (int i = 0; i < 4; ++i) {
                const int lx = gx + i % 2, lz = gz + i / 2;
                Rng r(rng::hash(seed, cell.x, cell.z, lz * kLotsPerSide + lx));
                const Footprint lot = lotFootprint(lx, lz, 1);
                const Mix& mix = mixAt(plan, cell, lot.centre());
                const bool build = r.chance(mix.build) && !inPlaza(cell, lot.centre());
                const BuildingType type = pickType(r, mix);
                const std::uint64_t s = r.next();
                // Rows face each other in pairs across the gap between them: a street, with
                // back yards on the gaps in between.
                if (build) place({type, lot, lz % 2 == 0 ? 0 : 2, s, {}, 0.0f, 0.0f});
            }
        }
    return out;
}

std::vector<Vertex> generateCell(std::uint64_t seed, grid::CellCoord cell, int lod) {
    return generateCell(town::Plan(seed), cell, lod);
}

std::vector<Vertex> generateCell(const town::Plan& plan, grid::CellCoord cell, int lod) {
    std::vector<Vertex> v;
    addTerrain(v, plan.island(), cell, lod);
    addRoads(v, plan, cell, lod);
    MeshBuilder m(v);
    for (const Placement& p : planCell(plan, cell)) {
        const std::size_t first = v.size();
        generateBuilding(m, p.type, p.seed, p.lot, p.front, lod);  // stands on y = 0
        const std::size_t end = v.size();
        addFoundation(v, first, p);
        for (std::size_t i = first; i < end; ++i) v[i].pos.y += p.base;
    }
    return v;
}

}  // namespace gen
