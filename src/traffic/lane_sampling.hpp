#pragma once
#include "traffic/lanes.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace traffic {
inline std::vector<grid::CellCoord> laneCells(const Lane &lane) {
    std::vector<grid::CellCoord> cells;
    std::unordered_set<std::uint64_t> seen;
    const auto add = [&](grid::CellCoord c) {
        if (seen.insert(grid::key(c)).second) cells.push_back(c);
    };
    for (std::size_t i = 1; i < lane.pts.size(); ++i) {
        const auto a = lane.pts[i - 1], b = lane.pts[i], d = b - a;
        auto c = grid::cellAt(a.x, a.y);
        const auto end = grid::cellAt(b.x, b.y);
        const int sx = (d.x > 0) - (d.x < 0), sz = (d.y > 0) - (d.y < 0);
        const double inf = std::numeric_limits<double>::infinity();
        double tx = sx ? ((c.x + (sx > 0)) * grid::kCellSize - a.x) / d.x : inf;
        double tz = sz ? ((c.z + (sz > 0)) * grid::kCellSize - a.y) / d.y : inf;
        const double dx = sx ? grid::kCellSize / std::abs(d.x) : inf;
        const double dz = sz ? grid::kCellSize / std::abs(d.y) : inf;
        add(c);
        while (c != end) {
            const double next = std::min(tx, tz);
            if (tx <= next) {
                c.x += sx;
                tx += dx;
            }
            if (tz <= next) {
                c.z += sz;
                tz += dz;
            }
            add(c);
        }
    }
    return cells;
}

inline std::optional<double> localLaneArc(const Lane &lane, glm::dvec2 lo, glm::dvec2 hi, float pick) {
    std::vector<glm::dvec2> intervals;
    double total = 0;
    for (std::size_t i = 1; i < lane.pts.size(); ++i) {
        const auto a = lane.pts[i - 1], d = lane.pts[i] - a;
        double first = 0, last = 1;
        bool valid = true;
        for (int axis = 0; axis < 2; ++axis) {
            if (std::abs(d[axis]) < 1e-12) {
                if (a[axis] < lo[axis] || a[axis] > hi[axis]) valid = false;
            } else {
                const double t0 = (lo[axis] - a[axis]) / d[axis], t1 = (hi[axis] - a[axis]) / d[axis];
                first = std::max(first, std::min(t0, t1));
                last = std::min(last, std::max(t0, t1));
            }
        }
        if (!valid || last <= first) continue;
        const double len = lane.at[i] - lane.at[i - 1];
        const double begin = std::max(4.0, lane.at[i - 1] + first * len);
        const double end = std::min(lane.length() - 4.0, lane.at[i - 1] + last * len);
        if (end <= begin) continue;
        intervals.push_back({begin, end});
        total += end - begin;
    }
    if (total <= 0) return std::nullopt;
    double offset = std::clamp(double(pick), 0.0, 1.0) * total;
    for (const auto interval : intervals) {
        const double length = interval.y - interval.x;
        if (offset <= length) return interval.x + offset;
        offset -= length;
    }
    return intervals.back().y;
}
} // namespace traffic
