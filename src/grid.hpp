                                                                                                  
                                                                                                
                                                                              
                                                                                            
#pragma once

#include <glm/glm.hpp>

#include <cmath>
#include <cstdint>

namespace grid {

inline constexpr double kTileSize = 8.0;           
inline constexpr int kCellTiles = 32;                           
inline constexpr double kCellSize = kTileSize * kCellTiles;
inline constexpr int kTravelScale = 10;
inline constexpr int kWorldCells = 640;                         
inline constexpr int kMinCell = -kWorldCells / 2;
inline constexpr int kMaxCell = kWorldCells / 2 - 1;
inline constexpr double kWorldHalf = kCellSize * kWorldCells / 2;                           

struct TileCoord {
    int x = 0, z = 0;
    friend constexpr bool operator==(TileCoord, TileCoord) = default;
};
struct CellCoord {
    int x = 0, z = 0;
    friend constexpr bool operator==(CellCoord, CellCoord) = default;
};

                                                                                       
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

                                                                 
constexpr TileCoord localTile(TileCoord t) {
    return {floorMod(t.x, kCellTiles), floorMod(t.z, kCellTiles)};
}
constexpr TileCoord worldTile(CellCoord c, TileCoord local) {
    return {c.x * kCellTiles + local.x, c.z * kCellTiles + local.z};
}

                                                 
constexpr glm::dvec2 tileOrigin(TileCoord t) { return glm::dvec2(t.x, t.z) * kTileSize; }
constexpr glm::dvec2 tileCentre(TileCoord t) {
    return tileOrigin(t) + glm::dvec2(kTileSize * 0.5);
}
constexpr glm::dvec2 cellOrigin(CellCoord c) { return glm::dvec2(c.x, c.z) * kCellSize; }

constexpr bool inWorld(CellCoord c) {
    return c.x >= kMinCell && c.x <= kMaxCell && c.z >= kMinCell && c.z <= kMaxCell;
}
constexpr bool inWorld(TileCoord t) { return inWorld(cellOf(t)); }

                                                                                 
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

                                                                              
constexpr std::uint64_t pack(std::int32_t a, std::int32_t b) {
    return std::uint64_t(std::uint32_t(a)) << 32 | std::uint32_t(b);
}
constexpr std::uint64_t key(CellCoord c) { return pack(c.x, c.z); }

                                                                                                
                                                                                             
enum class Zone : std::uint8_t { Downtown, Office, Residential, Industrial, Rural };

inline constexpr glm::dvec2 kTownCentre{0.0, 0.0};                     

}                   
