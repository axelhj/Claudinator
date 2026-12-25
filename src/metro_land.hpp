#pragma once

#include "metro.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <cmath>

namespace town {

                                                                     
                                                                     
inline ReserveUse reserveUse(const terrain::Island& land, const Metro& metro, glm::dvec2 p, double slope, double phase) {
    const auto offset = p - metro.centre;
    const auto axis = land.beachDir();
    const glm::dvec2 normal(-axis.y, axis.x);
    const double along = glm::dot(offset, axis), across = glm::dot(offset, normal);
    const double bend = metro.radius * (0.32 + 0.095 * std::sin(2.4 * along / metro.radius + phase));
    const double corridor = std::min(kLayoutSize * 0.88, 0.15 * metro.radius);
    if (std::abs(across - bend) <= corridor && (metro.radius < 9000. || std::abs(along) > 1600.)) {
        const double fringe = glm::length(offset) / metro.radius;
        return fringe >= 0.67 && slope < 0.075 ? ReserveUse::Fields : ReserveUse::Woodland;
    }

    // In a large urban area protect the bank itself. The rest of a riverside
    // borough can hold streets, with per-plot water clearance in populatePlots.
    const double buffer = metro.radius > 9000. ? 180. : kLayoutSize * .70;
    for (const auto& r : land.watershed().reaches()) {
        const auto a = r.from.position, b = r.to.position;
        if (glm::any(glm::lessThan(p, glm::min(a, b) - buffer)) ||
            glm::any(glm::greaterThan(p, glm::max(a, b) + buffer))) continue;
        const auto direction = b - a;
        const double t = std::clamp(glm::dot(p - a, direction) / glm::dot(direction, direction), 0.0, 1.0);
        const auto delta = p - a - t * direction;
        if (glm::dot(delta, delta) <= buffer * buffer) return ReserveUse::River;
    }
    return ReserveUse::None;
}

inline std::size_t urbanBudget(const terrain::Island& land, grid::Bounds bounds, bool extended) {
    const double extent = extended ? 68000.0 : 1.28 * land.mainlandRadius() + 2600.0;
    const auto lo = layoutAt(land.mainCentre() - extent), hi = layoutAt(land.mainCentre() + extent);
    std::size_t landTiles = 0;
    for (int z = lo.y; z <= hi.y; ++z)
        for (int x = lo.x; x <= hi.x; ++x) {
            const auto p = layoutCentre({x, z});
            const double coast = extended && land.farShore(p) < 0.0 ? land.shore(p) : land.mainShore(p);
            if (bounds.contains(grid::cellAt(p.x, p.y)) && coast > kLayoutSize * 0.75) ++landTiles;
        }
    return std::max(std::size_t(1), landTiles * 45 / 100);
}

}                   
