#pragma once
#include "roads.hpp"
#include "grid.hpp"
#include <vector>

namespace crop_checks {
struct Segment { glm::dvec2 a, b; double half; };
inline std::vector<Segment> nearby(const std::vector<const town::Road*>& roads, grid::CellCoord cell) {
    const auto lo = grid::cellOrigin(cell), hi = lo + grid::kCellSize;
    std::vector<Segment> out;
    for (const auto* road : roads)
        for (std::size_t k = 1; k < road->pts.size(); ++k) {
            const auto a = road->pts[k - 1], b = road->pts[k];
            const double half = road->halfCorridor();
            if (glm::any(glm::lessThan(glm::max(a, b) + half, lo)) ||
                glm::any(glm::greaterThan(glm::min(a, b) - half, hi))) continue;
            out.push_back({a, b, half});
        }
    return out;
}
inline bool clear(glm::dvec2 p, const std::vector<Segment>& segments) {
    for (const auto& s : segments)
        if (town::segmentDistance(p, s.a, s.b) <= s.half) return false;
    return true;
}
}
