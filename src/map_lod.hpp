#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <vector>
#include <compare>
#include <cmath>
#include <cstdint>

namespace town {

inline constexpr int kMapTileLevels = 16;
inline constexpr int kMapTilePixels = 192;
inline constexpr int kMapTileBudget = 96;

// A whole-country overview can span tens of kilometres per pixel.
// At street scale preview the area under the camera instead. Snapping
// the sampling grid avoids shimmering as adjacent previews overlap.
struct MapPreview {
    using Point=glm::dvec2;
    Point centre{};
    double half=0.;
    int size=0;
    bool operator==(const MapPreview&) const = default;

    static MapPreview area(Point p,Point extent) {
        const double radius=std::max(extent.x,extent.y);
        const double pitch=std::exp2(std::ceil(std::log2(std::max(.5,2.75*radius/kMapTilePixels))));
        return {glm::round(p/pitch)*pitch,.5*kMapTilePixels*pitch,kMapTilePixels};
    }
    static MapPreview chart(double half) { return {Point(0.),half,768}; }

    bool covers(Point p,Point extent) const {
        return size && glm::all(glm::lessThanEqual(glm::abs(p-centre)+extent,Point(half)));
    }
    bool useful(Point p,Point extent) const {
        return covers(p,extent) && half<=8.*std::max(extent.x,extent.y);
    }
};

struct MapTileKey {
    int level = 0, x = 0, y = 0;
    auto operator<=>(const MapTileKey&) const = default;
};

// Every parent contains exactly four children. This keeps the coarser tile
// usable during a zoom, even before one child has finished streaming.
inline constexpr double mapTileTexel(int level) { return .5*double(1u<<level); }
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

inline int mapTileLevel(double metresPerPixel, glm::dvec2 lo, glm::dvec2 hi) {
    for (int level = 0; level < kMapTileLevels; ++level)
        if (metresPerPixel <= 2.0 * mapTileTexel(level) &&
            mapTileRange(lo, hi, level).count() <= kMapTileBudget)
            return level;
    return kMapTileLevels;
}

inline void prioritizeMapTiles(std::vector<MapTileKey>& keys,glm::dvec2 centre) {
    const auto distance=[&](MapTileKey key) {
        const auto d=mapTileCorner(key)+mapTileSpan(key.level)*.5-centre;
        return glm::dot(d,d);
    };
    std::sort(keys.begin(),keys.end(),[&](MapTileKey a,MapTileKey b) {
        if (a.level!=b.level) return a.level>b.level;
        const double x=distance(a),y=distance(b);
        return x==y ? a<b : x<y;
    });
    keys.erase(std::unique(keys.begin(),keys.end()),keys.end());
}

}
