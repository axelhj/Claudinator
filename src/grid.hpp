// World grid (pure). A tile is 8 m, a cell is 32×32 tiles (256 m, the unit of streaming and LOD),
// and the world is 640×640 cells (164 km) centred on the origin. World positions are doubles so
// they stay exact far from the origin; meshes are built cell-local in floats.
// Tile (x, z) covers world [8x, 8x + 8) × [8z, 8z + 8) metres; negative indices are normal.
#pragma once

#include <glm/glm.hpp>

#include <cmath>
#include <cstdint>

namespace grid {

inline constexpr double kTileSize = 8.0;  // metres
inline constexpr int kCellTiles = 32;     // tiles per cell side
inline constexpr double kCellSize = kTileSize * kCellTiles;
inline constexpr int kTravelScale = 10;
inline constexpr int kWorldCells = 640;  // cells per world side
inline constexpr int kMinCell = -kWorldCells / 2;
inline constexpr int kMaxCell = kWorldCells / 2 - 1;
inline constexpr double kWorldHalf = kCellSize * kWorldCells / 2;  // world is [-half, half)

struct TileCoord {
    int x = 0, z = 0;
    friend constexpr bool operator==(TileCoord, TileCoord) = default;
};
struct CellCoord {
    int x = 0, z = 0;
    friend constexpr bool operator==(CellCoord, CellCoord) = default;
};

// Division and remainder that round toward -infinity (b > 0), so -1 / 32 is -1, not 0.
constexpr int floorDiv(int a, int b) { return (a >= 0 ? a : a - b + 1) / b; }
constexpr int floorMod(int a, int b) { return a - floorDiv(a, b) * b; }

inline TileCoord tileAt(double x, double z) {
    return {static_cast<int>(std::floor(x / kTileSize)),
            static_cast<int>(std::floor(z / kTileSize))};
}
constexpr CellCoord cellOf(TileCoord t) {
    return {floorDiv(t.x, kCellTiles), floorDiv(t.z, kCellTiles)};
}
inline CellCoord cellAt(double x, double z) { return cellOf(tileAt(x, z)); }

// Tile index within its cell, each component in [0, kCellTiles).
constexpr TileCoord localTile(TileCoord t) {
    return {floorMod(t.x, kCellTiles), floorMod(t.z, kCellTiles)};
}
constexpr TileCoord worldTile(CellCoord c, TileCoord local) {
    return {c.x * kCellTiles + local.x, c.z * kCellTiles + local.z};
}

// World-space xz of the minimum corner / centre.
constexpr glm::dvec2 tileOrigin(TileCoord t) { return glm::dvec2(t.x, t.z) * kTileSize; }
constexpr glm::dvec2 tileCentre(TileCoord t) {
    return tileOrigin(t) + glm::dvec2(kTileSize * 0.5);
}
constexpr glm::dvec2 cellOrigin(CellCoord c) { return glm::dvec2(c.x, c.z) * kCellSize; }

constexpr bool inWorld(CellCoord c) {
    return c.x >= kMinCell && c.x <= kMaxCell && c.z >= kMinCell && c.z <= kMaxCell;
}
constexpr bool inWorld(TileCoord t) { return inWorld(cellOf(t)); }

// Region bounds are local to the active plan and aligned to the streaming cells.
struct Bounds {
    glm::ivec2 halfCells{kWorldCells / 2};
    constexpr glm::dvec2 half() const { return glm::dvec2(halfCells) * kCellSize; }
    constexpr bool contains(CellCoord c) const {
        return c.x >= -halfCells.x && c.x < halfCells.x && c.z >= -halfCells.y && c.z < halfCells.y;
    }
    constexpr double mapHalf() const {
        return double(halfCells.x > halfCells.y ? halfCells.x : halfCells.y) * kCellSize;
    }
};

// Two ints as one map key (any values, negatives included); key(c) for cells.
constexpr std::uint64_t pack(std::int32_t a, std::int32_t b) {
    return std::uint64_t(std::uint32_t(a)) << 32 | std::uint32_t(b);
}
constexpr std::uint64_t key(CellCoord c) { return pack(c.x, c.z); }

// ---- Zones ----------------------------------------------------------------------------------
// The building mix of a place; town::Plan::zoneAt says which applies where (neighbourhoods).
enum class Zone : std::uint8_t { Downtown, Office, Residential, Industrial, Rural };

inline constexpr glm::dvec2 kTownCentre{0.0, 0.0};  // downtown's plaza

}  // namespace grid
