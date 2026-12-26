#pragma once

#include "parking_sites.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>

namespace town {

// Frontage lots reuse the same entrances, gardens, foliage exclusion and
// collision as in town. Only the owner of the whole lot may publish it.
inline void countryHomes(const Plan& plan, LayoutTile& tile) {
    const auto cell = tile.cell;
    if (plan.metro().tile(cell) || plan.metro().reserveAt(cell) != ReserveUse::None) return;
    const auto lo = glm::dvec2(cell) * kLayoutSize, hi = lo + kLayoutSize;
    const auto links = plan.countryRoads(lo - 36.0, hi + 36.0);
    if (links.roads.empty()) return;
    const auto& land = plan.island();
    const auto& net = plan.roads();
    const auto fits = [&](const Plot& plot) {
        const auto p = plot.centre;
        if (layoutAt(p) != cell || land.shore(p) < 70.0 || plan.waterReserved(p, 40.0) ||
            plan.nearRail(p, 55.0) || plan.onAirfield(p, 50.0) || plan.onHarbour(p, 50.0) ||
            slopeAt(land, p) > 0.12 || trackDistance(plan.tracks(), p) < 33.0) return false;
        for (int i = 0; i < 4; ++i) {
            const auto corner = plot.corner(i);
            if (layoutAt(corner) != cell || plan.waterReserved(corner, 15.0) || land.ground(corner) < 2.0) return false;
        }
        for (const auto& other : tile.plots)
            if (glm::distance(p, other.centre) < 0.5 * (glm::length(plot.size) + glm::length(other.size)) + 2.0) return false;
        for (const auto& hood : plan.hoods())
            if (glm::distance(p, hood.centre) < hood.reach * 1.4 + 135.0) return false;
        for (const auto& ref : links.roads)
            if (!footprintClearOfRoad(p, plot.front, plot.size * 0.5, *ref.road)) return false;
        for (std::size_t i = 0; i < net.roads.size(); ++i)
            if (net.near(i, p, 60.0) && !footprintClearOfRoad(p, plot.front, plot.size * 0.5 + 6.0, net.roads[i])) return false;
        return true;
    };
    Neighbourhood hood;
    hood.centre = layoutCentre(cell);
    hood.density = 1.19f;
    hood.suburb = true;
    tile.hoods.push_back(hood);
    const auto add = [&](Plot plot) {
        if (!fits(plot)) return;
        const auto at = grid::cellAt(plot.centre.x, plot.centre.y);
        tile.byCell[grid::key(at)].push_back(std::uint32_t(tile.plots.size()));
        tile.plots.push_back(plot);
    };
    for (const auto& ref : links.roads) {
        const auto& road = *ref.road;
        const auto& line = road.pts;
        Rng rng(rng::hash(ref.seedId, 0xCAB1));
        if (road.deadEnd) {
            if (!rng.chance(0.58f)) continue;
            const auto front = glm::normalize(line[line.size() - 2] - line.back());
            Plot cabin{line.back() - front * 20.0, front, {21.0, 25.0}, 0, grid::Zone::Residential, rng.next()};
            cabin.verge = 7.5f;
            add(cabin);
            continue;
        }
        if (!rng.chance(road.dirt ? 0.28f : 0.65f)) continue;
        const double centre = rng.uniform(0.18f, 0.82f);
        const double spread = rng.uniform(0.065f, 0.23f);
        for (std::size_t i = 1; i < line.size(); ++i) {
            const auto a = line[i - 1], b = line[i];
            if (std::abs((i - 0.5) / (line.size() - 1) - centre) > spread || glm::distance(a, b) < 42.0) continue;
            const auto dir = glm::normalize(b - a);
            for (const double sign : {-1.0, 1.0}) {
                if (!rng.chance(0.76f)) continue;
                const auto front = sign * glm::dvec2(-dir.y, dir.x);
                const auto gate = glm::mix(a, b, double(rng.uniform(0.41f, 0.59f)));
                const double depth = rng.uniform(27.0f, 39.0f);
                const auto p = gate - front * (depth * 0.5 + road.halfCorridor() + 2.4);
                Plot lot{p, front, {rng.uniform(23, 35), depth}, 0, grid::Zone::Residential, rng.next()};
                lot.verge = 2.4f;
                add(lot);
            }
        }
    }
}

}
