#pragma once

#include "plan.hpp"
#include "road_components.hpp"

namespace town {

// Local layout roads are loaded by tile, so a connection must stay in the tile
// and use an existing vertex of the persistent road network.
inline bool connectOutlyingStreets(RoadNet& net, const Plan& plan, glm::ivec2 cell, std::size_t first, bool dirt = false) {
    if (first == net.roads.size()) return false;
    const auto lo = glm::dvec2(cell) * kLayoutSize, hi = lo + kLayoutSize;
    const auto centre = (lo + hi) * 0.5;
    struct Link { double distance; glm::dvec2 local, network; std::size_t road; };
    std::vector<Link> links;
    const auto& roads = plan.roads();
    for (std::size_t i = 0; i < roads.roads.size(); ++i) {
        const auto& main = roads.roads[i];
        if (main.kind == RoadKind::Highway || main.dirt || !plan.roadHasAccess(i) || !roads.near(i, centre, kLayoutSize)) continue;
        for (const auto p : main.pts) {
            if (glm::any(glm::lessThanEqual(p, lo + 1.0)) || glm::any(glm::greaterThanEqual(p, hi - 1.0))) continue;
            for (std::size_t j = first; j < net.roads.size(); ++j) {
                const auto& road = net.roads[j];
                for (const auto end : {road.pts.front(), road.pts.back()}) {
                    const double distance = glm::distance(p, end);
                    if (distance < 1350.0) links.push_back({distance, end, p, j});
                }
            }
        }
    }
    std::stable_sort(links.begin(), links.end(), [](const auto& a, const auto& b) { return a.distance < b.distance; });
    for (std::size_t i = 0; i < std::min(links.size(), std::size_t(32)); ++i) {
        const auto& link = links[i];
        if (link.distance < 1e-6) {
            retainConnectedRoads(net, first, link.road);
            return true;
        }
        const auto& land = plan.island();
        const int steps = std::max(2, int(std::ceil(link.distance / 28.0)));
        std::vector<glm::dvec2> path{link.local};
        double last = land.ground(link.local);
        for (int j = 1; j <= steps; ++j) {
            const auto p = glm::mix(link.local, link.network, double(j) / steps);
            const double height = land.ground(p);
            if (std::abs(height - last) > .10 * link.distance / steps ||
                land.shore(p) < 70.0 || plan.waterReserved(p, 22.0) || plan.onAirfield(p, 35.0) ||
                plan.onHarbour(p, 25.0) || plan.nearRail(p, 28.0)) break;
            path.push_back(p);
            last = height;
        }
        if (path.size() != std::size_t(steps + 1)) continue;
        net.roads.push_back({dirt ? RoadKind::Collector : RoadKind::Arterial, dirt ? 4.2 : kCountryWidth,
                             0.0, -1, false, std::move(path)});
        net.roads.back().dirt = dirt;
        retainConnectedRoads(net, first, net.roads.size() - 1);
        return true;
    }
    return false;
}

}
