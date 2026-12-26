#pragma once

#include "gen/road_parts.hpp"

namespace gen {



inline std::optional<double> benchSurface(const terrain::Island& land, const roadparts::Near& near,
                                          const town::Road& road, std::size_t segment, double sign,
                                          glm::dvec2 point, int lod) {
    const auto a = road.pts[segment];
    const auto along = glm::normalize(road.pts[segment+1]-a);
    const auto across = glm::dvec2(-along.y,along.x);
    const double t = glm::dot(point-a,along);
    const double kerb = sign * road.width * .5;
    const double edge = kerb + sign * road.sidewalk;
    for (const auto& [start,end] : roadparts::sidewalkRuns(near,road,segment,sign)) {
        if (t-start < 1. || end-t < 1.) continue;
        roadparts::StreetSurface surface(*near.net, point - grid::kCellSize * .5);
        for (const auto* other : near.roads) surface.add(*other);
        const double step = surface.nearby(point, 26.) ? 2. : kRoadPiece * (1 << lod);
        const double from = start + std::floor((t-start)/step)*step;
        const double to = std::min(from+step,end);
        const auto corner = [&](double u, double v) {
            if (u==0.) u += roadparts::halfTurn(road,segment)*v;
            if (std::abs(u-glm::distance(a,road.pts[segment+1]))<1e-8)
                u -= roadparts::halfTurn(road,segment+1)*v;
            return a + along*u + across*v;
        };
        const auto p0 = corner(from,std::min(kerb,edge)), p1 = corner(from,std::max(kerb,edge));
        const auto p2 = corner(to,std::max(kerb,edge)), p3 = corner(to,std::min(kerb,edge));
        const auto cross = [](glm::dvec2 u,glm::dvec2 v){return u.x*v.y-u.y*v.x;};
        for (auto vertex : {p1,p3}) {
            const double area = cross(vertex-p0,p2-p0);
            if (std::abs(area)<1e-7) continue;
            const double u = cross(point-p0,p2-p0)/area, v = cross(vertex-p0,point-p0)/area;
            if (u<-.00001 || v<-.00001 || u+v>1.00001) continue;
            const auto height = [&](glm::dvec2 p) {
                return surface.height(p, town::roadHeight(land, p), 0., roadparts::roadLodLift(lod));
            };
            return height(p0) * (1. - u - v) + height(vertex) * u + height(p2) * v + kKerbHeight;
        }
    }
    return {};
}

}
