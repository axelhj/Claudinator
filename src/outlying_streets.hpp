#pragma once

#include "plan.hpp"
#include "district_junctions.hpp"
#include "road_components.hpp"
#include "street_setback.hpp"

namespace town {



inline bool connectOutlyingStreets(RoadNet& net, const Plan& plan, glm::ivec2 cell, std::size_t first, bool farm = false) {
    if (first == net.roads.size()) return false;
    const auto lo = glm::dvec2(cell) * kLayoutSize, hi = lo + kLayoutSize;
    const auto centre = (lo + hi) * 0.5;
    struct Link { double distance; glm::dvec2 local, network; std::size_t road; };
    std::vector<Link> links;
    const auto& roads = plan.roads();
    for (std::size_t i = 0; i < roads.roads.size(); ++i) {
        const auto& main = roads.roads[i];
        if (main.kind == RoadKind::Highway || main.slip || main.dirt || !plan.roadHasAccess(i) || !roads.near(i, centre, kLayoutSize)) continue;
        for (const auto p : main.pts) {
            if (glm::any(glm::lessThanEqual(p, lo + 1.0)) || glm::any(glm::greaterThanEqual(p, hi - 1.0))) continue;
            if (farm && !atGrade(roads,i,p)) continue;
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
        if (crossesInterchange(roads,link.local,link.network)) continue;
        const auto& land = plan.island();
        const int steps = std::max(2, int(std::ceil(link.distance / 28.0)));
        std::vector<glm::dvec2> path{link.local};
        // Give a long farm approach a gentle bend, keeping the exact gate
        // and road contact. Retain the straight route around obstacles.
        const auto axis=(link.network-link.local)/link.distance;
        const auto side=glm::dvec2(-axis.y,axis.x)*std::min(44.,link.distance*.058);
        for (int bend=farm && steps>=5 ? 2 : 0;bend>=0;--bend) {
            path.resize(1);
            double last=land.ground(link.local);
            for (int j=1;j<=steps;++j) {
                const double t=double(j)/steps;
                auto p=glm::mix(link.local,link.network,t);
                if (bend && j<steps) p+=side*((bend==2 ? 1. : -1.)*std::sin(t*6.28318530718)*4.*t*(1.-t));
                const double height=land.ground(p);
                if (std::abs(height-last)>.10*glm::distance(p,path.back()) ||
                    land.shore(p)<70. || plan.waterReserved(p,22.) || plan.onAirfield(p,35.) ||
                    plan.onHarbour(p,25.) || plan.nearRail(p,28.) ||
                    (bend && (glm::any(glm::lessThan(p,lo)) || glm::any(glm::greaterThan(p,hi)) ||
                              crossesInterchange(roads,path.back(),p)))) break;
                path.push_back(p);
                last=height;
            }
            if (path.size()==std::size_t(steps+1)) break;
        }
        if (path.size()!=std::size_t(steps+1)) continue;
        const bool dirt=farm && net.roads[link.road].dirt;
        net.roads.push_back({farm ? RoadKind::Collector : RoadKind::Arterial, farm ? 4.2 : kCountryWidth,
                             0.0, -1, false, std::move(path)});
        net.roads.back().dirt=dirt;
        retainConnectedRoads(net, first, net.roads.size() - 1);
        return true;
    }
    return false;
}

}
