#pragma once

#include "plan.hpp"
#include "rng.hpp"
#include "road_components.hpp"
#include "street_setback.hpp"

namespace town {

inline LayoutTile villageTile(const Plan& plan, LayoutTile out, int index) {
    const auto& hood = plan.hoods()[index];
    const auto entry = plan.towns()[hood.town].villageEntry;
    out.use = District::Suburb;
    out.hoods = {plan.hoods().front(), hood};
    std::optional<SquareSite> square;
    auto& net = out.streets;
    const auto first = net.roads.size();
    const auto salt = rng::hash(plan.seed(), 0xC711A6E, out.cell.x, out.cell.y);
    const StreetSetback setback(plan.roads(), hood.centre, 900.);
    glm::dvec2 goal = hood.centre;
    for (auto& road : buildStreets(plan.island(), out.hoods, 1, square, salt)) {
        if (road.pts.size() < 2) continue;
        setback.trim(road);
        if (road.pts.size() < 2) continue;
        road.town = hood.town;
        for (auto p : road.pts)
            if (glm::distance(p, entry) < glm::distance(goal, entry) || goal == hood.centre) goal = p;
        net.roads.push_back(std::move(road));
    }
    if (glm::distance(entry, goal) > .01)
        net.roads.push_back({RoadKind::Collector, 7., 1.5, 1, false, {entry, goal}, 0, hood.town});
    retainConnectedRoads(net, first, net.roads.size() - 1);
    if (square) net.squares.push_back(*square);
    return out;
}

} // namespace town
