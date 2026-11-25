// Cell detail generator (pure, thread-safe). Until roads exist (stage 6) a cell is its terrain
// (gen/terrain_mesh.hpp) plus a grid of 3×3-tile lots with a 1-tile gap between them. Each 2×2
// group of lots is either one big building (a downtown tower block, a big warehouse) or up to
// four buildings, one per lot; the neighbourhood zone (town::Plan) picks the types; nothing is
// built on greenbelt. The plaza round the town centre stays
// empty for the test scene and the building showcase.
// Every building stands at the highest ground of its pad (the lot grown to whole tiles, the
// same at every LOD), with a foundation skirt round its ground-floor outline down into the
// terrain. Lots on the beach, in the sea, or on ground that drops more than kMaxPadDrop across
// the pad stay empty.
#pragma once

#include "gen/building.hpp"
#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"
#include "terrain.hpp"

#include <cstdint>
#include <vector>

namespace gen {

inline constexpr int kLodCount = 3;       // 0 = full detail .. 2 = far skyline
inline constexpr int kLotPitch = 4;       // tiles: 1 gap + 3 lot
inline constexpr int kLotsPerSide = grid::kCellTiles / kLotPitch;
inline constexpr double kPlazaRadius = 64.0;  // m around grid::kTownCentre with no buildings
inline constexpr float kMinPadGround = 1.8f;  // m above the sea: lower is beach
inline constexpr float kMaxPadDrop = 4.0f;    // m between the highest and lowest pad corner

// One building in a cell: cell-local lot, the wall facing the street, its own seed, and the
// pad it stands on (absolute y of the top, where the building starts, and of the footing).
struct Placement {
    BuildingType type = BuildingType::Office;
    Footprint lot;
    int front = 0;
    std::uint64_t seed = 0;
    Footprint pad;
    float base = 0.0f, footing = 0.0f;
};

// The buildings of a cell (same for every LOD). Depends only on (island seed, cell).
std::vector<Placement> planCell(const town::Plan& plan, grid::CellCoord cell);
std::vector<Placement> planCell(std::uint64_t seed, grid::CellCoord cell);

// Vertices are cell-local: x, z in [0, kCellSize] from the cell's minimum corner, y absolute.
// The result depends only on (seed, cell, lod), never on what was generated before.
std::vector<Vertex> generateCell(const town::Plan& plan, grid::CellCoord cell, int lod);
std::vector<Vertex> generateCell(std::uint64_t seed, grid::CellCoord cell, int lod);

}  // namespace gen
