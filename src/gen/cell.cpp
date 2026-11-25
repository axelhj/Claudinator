#include "gen/cell.hpp"

#include "rng.hpp"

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

const Mix& mixAt(grid::CellCoord cell, glm::vec2 local) {
    const glm::dvec2 p = grid::cellOrigin(cell) + glm::dvec2(local);
    return kMixes[static_cast<std::size_t>(grid::zoneAt(grid::tileAt(p.x, p.y)))];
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

}  // namespace

std::vector<Placement> planCell(std::uint64_t seed, grid::CellCoord cell) {
    std::vector<Placement> out;
    for (int gz = 0; gz < kLotsPerSide; gz += 2)
        for (int gx = 0; gx < kLotsPerSide; gx += 2) {
            // One building on the whole group? Not if any of its lots is in the plaza.
            const Footprint group = lotFootprint(gx, gz, 2);
            Rng g(rng::hash(seed, cell.x, cell.z, 1000 + gz * kLotsPerSide + gx));
            bool merge = g.chance(mixAt(cell, group.centre()).merge);
            for (int i = 0; i < 4; ++i)
                merge = merge && !inPlaza(cell, lotFootprint(gx + i % 2, gz + i / 2, 1).centre());
            const BuildingType groupType = pickType(g, mixAt(cell, group.centre()));
            const int groupFront = int(g.below(4));
            const std::uint64_t groupSeed = g.next();
            if (merge) {
                // Big buildings stand back from the group edge a little.
                const Footprint lot = group.inset(g.uniform(1.0f, 6.0f));
                out.push_back({groupType, lot, groupFront, groupSeed});
                continue;
            }
            for (int i = 0; i < 4; ++i) {
                const int lx = gx + i % 2, lz = gz + i / 2;
                Rng r(rng::hash(seed, cell.x, cell.z, lz * kLotsPerSide + lx));
                const Footprint lot = lotFootprint(lx, lz, 1);
                const Mix& mix = mixAt(cell, lot.centre());
                const bool build = r.chance(mix.build) && !inPlaza(cell, lot.centre());
                const BuildingType type = pickType(r, mix);
                const std::uint64_t s = r.next();
                // Rows face each other in pairs across the gap between them: a street, with
                // back yards on the gaps in between.
                if (build) out.push_back({type, lot, lz % 2 == 0 ? 0 : 2, s});
            }
        }
    return out;
}

std::vector<Vertex> generateCell(std::uint64_t seed, grid::CellCoord cell, int lod) {
    std::vector<Vertex> v;
    const float half = static_cast<float>(grid::kCellSize) * 0.5f;
    addQuad(v, {half, 0, half}, {0, 0, half}, {half, 0, 0}, {Material::Ground});
    MeshBuilder m(v);
    for (const Placement& p : planCell(seed, cell))
        generateBuilding(m, p.type, p.seed, p.lot, p.front, lod);
    return v;
}

}  // namespace gen
