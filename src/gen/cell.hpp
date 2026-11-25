// Cell detail generator (pure, thread-safe). Until real lots and buildings exist (stages 3–4)
// a cell is a ground quad plus one seeded placeholder box per 3×3-tile lot, with a 1-tile gap
// between lots. Box size and material follow the zone; the plaza around the town centre is
// left empty for the material test scene.
#pragma once

#include "grid.hpp"
#include "scene.hpp"

#include <cstdint>
#include <vector>

namespace gen {

inline constexpr int kLodCount = 3;       // 0 = full detail .. 2 = far skyline
inline constexpr int kLotPitch = 4;       // tiles: 1 gap + 3 lot
inline constexpr double kPlazaRadius = 64.0;  // m around grid::kTownCentre with no boxes

// Vertices are cell-local: x, z in [0, kCellSize] from the cell's minimum corner, y absolute.
// The result depends only on (seed, cell, lod), never on what was generated before.
std::vector<Vertex> generateCell(std::uint64_t seed, grid::CellCoord cell, int lod);

}  // namespace gen
