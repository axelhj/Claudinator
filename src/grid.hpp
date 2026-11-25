// World grid (pure). A tile is 8 m, a cell is 32×32 tiles (256 m, the unit of streaming and LOD),
// and the world is 64×64 cells (16 km) centred on the origin. World positions are doubles so
// they stay exact far from the origin; meshes are built cell-local in floats.
// Tile (x, z) covers world [8x, 8x + 8) × [8z, 8z + 8) metres; negative indices are normal.
#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <cstdint>

namespace grid {

inline constexpr double kTileSize = 8.0;  // metres
inline constexpr int kCellTiles = 32;     // tiles per cell side
inline constexpr double kCellSize = kTileSize * kCellTiles;
inline constexpr int kWorldCells = 64;  // cells per world side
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

// ---- World plan ------------------------------------------------------------------------------
enum class Use : std::uint8_t { Lot, Road, Path, Park, Water };
// Ordered from the centre outward.
enum class Zone : std::uint8_t { Downtown, Office, Residential, Industrial, Rural };

struct Tile {
    Use use = Use::Lot;
    Zone zone = Zone::Rural;
    std::uint32_t lotId = 0;  // 0 = none
};

// Zones are radial rings around the town centre for now (roads and coast reshape them later).
inline constexpr glm::dvec2 kTownCentre{0.0, 0.0};
inline constexpr std::array<double, 4> kZoneOuterRadius{400.0, 900.0, 2200.0, 3200.0};  // m

inline Zone zoneAt(TileCoord t) {
    const double r = glm::length(tileCentre(t) - kTownCentre);
    for (std::size_t i = 0; i < kZoneOuterRadius.size(); ++i)
        if (r < kZoneOuterRadius[i]) return static_cast<Zone>(i);
    return Zone::Rural;
}

// Every tile is a bare lot until roads (stage 4) and water (stage 6) exist.
inline Tile planTile(TileCoord t) { return {Use::Lot, zoneAt(t), 0}; }

// Flat ground until terrain (stage 6); placement and the walk camera read only this.
constexpr float groundHeight(TileCoord) { return 0.0f; }
inline float groundHeight(double x, double z) { return groundHeight(tileAt(x, z)); }

}  // namespace grid
