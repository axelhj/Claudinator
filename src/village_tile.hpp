#pragma once

#include "plan.hpp"
#include "rng.hpp"
#include "road_components.hpp"
#include "street_setback.hpp"

namespace town {

// Entry zero represents the district outside the tile. The first active
// town is unrelated and can change as the streaming window moves.
inline Neighbourhood outsideHood(const Plan& plan,glm::ivec2 cell) {
    if (!plan.frame().streaming && !plan.hoods().empty()) return plan.hoods().front();
    Neighbourhood edge;
    edge.centre=layoutCentre(cell)+glm::dvec2(4.*kLayoutSize,0.);
    edge.reach=0.;
    edge.town=-1; // There is no designated city-zero plan for streets to inherit.
    return edge;
}

// Short cross streets between gently curved lanes. Each street ends on
// another street, and the centre cross street receives the access road.
inline std::vector<Road> beachBlocks(const Neighbourhood& h, std::uint64_t seed) {
    Rng r(seed);
    const double depth = r.uniform(84.f,108.f), pitch = r.uniform(60.f,72.f);
    const int half = r.chance(.65f) ? 2 : 1;
    const double bend = r.uniform(-11.f,11.f);
    std::vector<Road> rows;
    for (int i=-1; i<=1; ++i) {
        Road row{RoadKind::Street,6.2,1.8,1,false,{}};
        for (int j=-half; j<=half; ++j) {
            const double bow = bend*(j*j)/double(half*half);
            row.pts.push_back(h.centre+h.u()*(depth*i+bow)+h.v()*(pitch*j));
        }
        rows.push_back(std::move(row));
    }
    for (int j=0; j<=2*half; ++j) {
        const bool main = j==half;
        rows.push_back({main ? RoadKind::Collector : RoadKind::Street,main ? 7. : 5.8,1.65,1,false,
                        {rows[0].pts[j],rows[1].pts[j],rows[2].pts[j]}});
    }
    return rows;
}

inline LayoutTile villageTile(const Plan& plan, LayoutTile out, int index) {
    const auto& hood = plan.hoods()[index];
    const auto entry = plan.towns()[hood.town].villageEntry;
    out.use = District::Suburb;
    out.hoods = {outsideHood(plan,out.cell), hood};
    std::optional<SquareSite> square;
    auto& net = out.streets;
    const auto first = net.roads.size();
    const auto salt = rng::hash(plan.seed(), 0xC711A6E, out.cell.x, out.cell.y);
    const StreetSetback setback(plan.roads(), hood.centre, 900.);
    glm::dvec2 goal = hood.centre;
    auto streets = hood.seaside ? beachBlocks(hood,salt) : buildStreets(plan.island(),out.hoods,1,square,salt);
    for (auto& road : streets) {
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

}
