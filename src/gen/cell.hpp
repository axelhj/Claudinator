// Cell detail generator (pure, thread-safe). Until roads exist (stage 4) a cell is a ground
// quad plus a grid of 3×3-tile lots with a 1-tile gap between them. Each 2×2 group of lots is
// either one big building (a downtown tower block, a big warehouse) or up to four buildings,
// one per lot; the zone picks the types. The plaza round the town centre stays empty for the
// test scene and the building showcase.
#pragma once

#include "gen/building.hpp"
#include "grid.hpp"
#include "scene.hpp"

#include <cstdint>
#include <vector>

namespace gen {

inline constexpr int kLodCount = 3;       // 0 = full detail .. 2 = far skyline
inline constexpr int kLotPitch = 4;       // tiles: 1 gap + 3 lot
inline constexpr int kLotsPerSide = grid::kCellTiles / kLotPitch;
inline constexpr double kPlazaRadius = 64.0;  // m around grid::kTownCentre with no buildings

// One building in a cell: cell-local lot, the wall facing the street, its own seed.
struct Placement {
    BuildingType type = BuildingType::Office;
    Footprint lot;
    int front = 0;
    std::uint64_t seed = 0;
};

// The buildings of a cell (same for every LOD). Depends only on (seed, cell).
std::vector<Placement> planCell(std::uint64_t seed, grid::CellCoord cell);

// Vertices are cell-local: x, z in [0, kCellSize] from the cell's minimum corner, y absolute.
// The result depends only on (seed, cell, lod), never on what was generated before.
std::vector<Vertex> generateCell(std::uint64_t seed, grid::CellCoord cell, int lod);

}  // namespace gen
