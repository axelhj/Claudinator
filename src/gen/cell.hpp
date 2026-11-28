// Cell detail generator (pure, thread-safe). A cell is its terrain (gen/terrain_mesh.hpp), the
// roads it owns (gen/road_mesh.hpp) and a building on most plots (town::Plot) whose centre lies
// in it: the zone picks the type, the plot's front faces its street, and houses and barns are
// a little askew. Offices and warehouses take a front part of their plot, houses stand at a
// seeded setback with a back yard. Every building stands at the highest ground under its own
// footprint (not the plot), each of its walls on the ground carrying on down to the lowest as
// a foundation; buildings on the beach or on ground that drops more than kMaxPadDrop stay unbuilt.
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
inline constexpr float kMinPadGround = 1.8f;  // m above the sea: lower is beach
inline constexpr float kMaxPadDrop = 4.0f;    // m between the highest and lowest pad corner

// One building in a cell: its lot centred on the origin with the street side at +z (front 0),
// placed at `centre` (cell-local xz) with +z turned to `forward`; its own seed; the absolute y of
// the pad top (where the building starts) and of the footing.
struct Placement {
    BuildingType type = BuildingType::Office;
    Footprint lot;        // what the building is generated in (a plot, or a part of one)
    Footprint footprint;  // the ground it covers, same frame as lot
    glm::vec2 centre{0.0f}, forward{0.0f, 1.0f};
    std::uint64_t seed = 0;
    float base = 0.0f, footing = 0.0f;
    int plot = -1;  // index into town::Plan::plots(); -1 = none (farmsteads)
};

// The buildings of a cell (same for every LOD). Depends only on (island seed, cell).
// Low downtown patches: noise picks some blocks at least kLowFromCentre from the town centre
// (likelier further out), where buildings stay at 5 floors or under: lofts, old offices, small
// warehouses instead of high-rises.
inline constexpr double kLowFromCentre = 160.0;
bool lowDowntown(const town::Plan& plan, glm::dvec2 p);
std::vector<Placement> planCell(const town::Plan& plan, grid::CellCoord cell);
std::vector<Placement> planCell(std::uint64_t seed, grid::CellCoord cell);

// Vertices are cell-local: x, z in [0, kCellSize] from the cell's minimum corner, y absolute.
// The result depends only on (seed, cell, lod), never on what was generated before.
std::vector<Vertex> generateCell(const town::Plan& plan, grid::CellCoord cell, int lod);
std::vector<Vertex> generateCell(std::uint64_t seed, grid::CellCoord cell, int lod);
// The cell's buildings alone (planCell), on their pads with their foundations, cell-local;
// the far ground draws distant towns with them (world::farTerrain).
void addCellBuildings(std::vector<Vertex>& v, const town::Plan& plan, grid::CellCoord cell, int lod);

}  // namespace gen
