// A cutting along a closed polyline (the railway's; town/railway.hpp), applied by
// Island::ground: within `half` of the line the ground is lowered to its floor (interpolated
// along it), past that it rises at 1 in `batter` back to the natural ground; never raised. The
// floor must stay within (kReach - half) / batter of the natural ground (the index's reach).
// A segment with a NaN floor at either end is not cut (a tunnel: its mouth is a steep face).
#pragma once

#include "grid.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace terrain {

struct Cut {
    static constexpr double kReach = 64.0;  // m round each cell its index covers
    std::vector<glm::dvec2> pts;            // a closed loop
    std::vector<float> floor;               // at each point; NaN: not cut (a tunnel)
    double half = 6.5, batter = 1.5;
    std::vector<float> widths;  // optional half-width at each point
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> index;  // segments by cell

    bool empty() const { return pts.size() < 3; }
    void buildIndex();
    double apply(glm::dvec2 p, double h) const;  // h: the ground there before
};

}  // namespace terrain
