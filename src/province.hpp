#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>
#include <utility>
#include "regions.hpp"

namespace town::province {

inline constexpr double span = 262144.;
using Point = glm::dvec2;
using Key = glm::ivec2;
inline Key cell(Point p) { return Key(glm::floor(p / span + .5)); }
inline Point centre(Key key) { return Point(key) * span; }

inline Key first(const RegionFrame& f) {
    return f.province-Key((f.neighbours&1)!=0,(f.neighbours&4)!=0);
}
inline Key last(const RegionFrame& f) {
    return f.province+Key((f.neighbours&2)!=0,(f.neighbours&8)!=0);
}
inline Point lower(const RegionFrame& f) { return centre(first(f))-span*.5; }
inline Point upper(const RegionFrame& f) { return centre(last(f))+span*.5; }

inline std::pair<Key,Key> range(const RegionFrame& f,double pitch,Key legacy) {
    if (!f.streaming) return {-legacy,legacy};
    const auto clip=Point(kChartSpan*.5);
    return {Key(glm::floor(glm::max(-clip,lower(f))/pitch)),
            Key(glm::ceil(glm::min(clip,upper(f))/pitch))};
}

struct Bypass {
    double radius=0.,industrialBearing=0.;
    std::vector<Point> inner,outer;
};

struct Settlement {
    std::uint64_t id;
    Point centre;
    int population;
    Point anchor;
    int town = -1;
    int catchment = population; // Regional airport demand before splitting out the urban population.
    Bypass bypass{};

    double urbanScale() const { return std::sqrt(double(population)/catchment); }
};

struct Outlet {
    Point at;
    Point outward;  // Unit normal pointing to the neighbouring cell.
    bool highway;
    bool rail;
};

struct Sketch {
    Key key;
    std::uint64_t id;
    double wilderness;
    std::vector<Settlement> settlements;
    std::vector<Outlet> outlets;
    std::vector<int> airfields; // Indices in Plan::airfields().
};

}
