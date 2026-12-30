#pragma once

#include <glm/glm.hpp>

#include <array>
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

// Clip secondary surveys to the same chart-space lattice as the planner.
// Include the outer pitch intersecting the window, never renumber samples.
inline std::pair<Key,Key> range(const RegionFrame& f,double pitch,Key legacy) {
    if (!f.streaming) return {-legacy,legacy};
    const auto c=centre(f.province);
    const auto clip=Point(kChartSpan*.5);
    return {Key(glm::floor(glm::max(-clip,c-span*1.5)/pitch)),
            Key(glm::ceil(glm::min(clip,c+span*1.5)/pitch))};
}

struct Settlement {
    std::uint64_t id;
    Point centre;
    int population;
    Point anchor; // Updated to an actual public road node during layout.
    int town = -1;
};

struct Outlet {
    Point at;       // Shared point on the edge in chart metres.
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

} // namespace town::province
