#pragma once

#include <glm/glm.hpp>

#include <array>
#include <compare>
#include <cstdint>

namespace town {

inline constexpr int kMapTileLevels = 6;
inline constexpr int kMapTilePixels = 192;
inline constexpr int kMapTileBudget = 96;

struct MapTileKey {
    int level = 0, x = 0, y = 0;
    auto operator<=>(const MapTileKey&) const = default;
};

inline double mapTileTexel(int level) {
    constexpr std::array<double, kMapTileLevels> metresPerTexel{2.0, 12.0, 72.0, 432.0, 2592.0, 15552.0};
    return metresPerTexel[level];
}
inline double mapTileSpan(int level) { return kMapTilePixels * mapTileTexel(level); }
inline glm::dvec2 mapTileCorner(MapTileKey key) {
    return glm::dvec2(key.x, key.y) * mapTileSpan(key.level);
}
inline MapTileKey mapTileAt(glm::dvec2 p, int level) {
    const auto cell = glm::ivec2(glm::floor(p / mapTileSpan(level)));
    return {level, cell.x, cell.y};
}

struct MapTileRange {
    MapTileKey first, last;
    std::int64_t count() const {
        return (std::int64_t(last.x) - first.x + 1) * (last.y - first.y + 1);
    }
};

inline MapTileRange mapTileRange(glm::dvec2 lo, glm::dvec2 hi, int level) {
    return {mapTileAt(lo, level), mapTileAt(hi, level)};
}

// At overview scale a world image needs only one draw and no detailed tile jobs.
inline int mapTileLevel(double metresPerPixel, glm::dvec2 lo, glm::dvec2 hi) {
    for (int level = 0; level < kMapTileLevels; ++level)
        if (metresPerPixel <= 2.0 * mapTileTexel(level) &&
            mapTileRange(lo, hi, level).count() <= kMapTileBudget)
            return level;
    return kMapTileLevels;
}

}
