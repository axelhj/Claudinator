#pragma once

#include "plan.hpp"
#include "parking_sites.hpp"

namespace town {

// A pair of small billets sharing a roadside frontage in the backcountry.
// Prefer long, unbuilt stretches with a level walk to the existing road.
inline std::vector<Outpost> remoteBarracks(const Plan& plan) {
    std::vector<Outpost> sites;
    if (plan.showcase()!=Showcase::None) return sites;
    const auto& net = plan.roads();
    const auto& land = plan.island();
    const auto seed = rng::hash(plan.seed(),0xB44A);
    if (net.roads.empty()) return sites;
    const auto available = [&](glm::dvec2 c, glm::dvec2 front, glm::dvec2 right, double setback) {
        if (glm::length(c)<11000. || plan.metro().district(c)!=District::Rural ||
            plan.onAirfield(c,1800.) || plan.onHarbour(c,640.) || plan.nearRail(c,80.) ||
            plan.waterReserved(c,45.) || land.shore(c)<85. || plan.land(c).cultivation>.48 ||
            trackDistance(plan.tracks(),c)<38. || glm::distance(c, plan.farmAt(c).site)<80.) return false;
        for (const auto& other : sites) if (glm::distance(c,other.centre)<10000.) return false;
        for (const auto& hood : plan.hoods()) if (glm::distance(c,hood.centre)<hood.reach+1800.) return false;
        for (const auto& stop : plan.stops()) if (glm::distance(c,stop.centre)<1200.) return false;
        // A whole station has to fit, with the entrances level enough for stairs.
        double lo = 1e9, hi = -1e9;
        for (double x : {-21.,-12.,-3.,3.,12.,21.}) for (double z : {-5.,0.,5.,setback}) {
            const auto p = c+x*right+z*front;
            const double h = land.ground(p);
            lo = std::min(lo,h);
            hi = std::max(hi,h);
            if (h<4. || hi-lo>1.55 || plan.waterReserved(p,3.)) return false;
        }
        // Only a handful of finalists need full streamed layout queries.
        const auto streets = plan.roadsNear(c-54.,c+54.);
        for (const auto& ref : streets.roads)
            if (!footprintClearOfRoad(c,front,{23.,7.},*ref.road)) return false;
        if (layoutAt(c-52.)!=layoutAt(c+52.)) return false;
        if (auto tile = plan.layout(layoutAt(c)))
            for (const auto& plot : tile->plots)
                if (glm::distance(c,plot.centre)<110.+glm::length(plot.size)*.5) return false;
        return true;
    };
    for (std::size_t k=0; k<net.roads.size() && sites.size()<24; ++k) {
        const auto id = (seed%net.roads.size()+k)%net.roads.size();
        const auto& road = net.roads[id];
        if (road.hood>=0 || road.kind!=RoadKind::Arterial || road.slip || road.dirt ||
            road.highwayRoute() || road.sidewalk>0. || road.pts.size()<2) continue;
        const auto offset = rng::hash(seed,id)%(road.pts.size()-1);
        for (std::size_t j=0; j<road.pts.size()-1; ++j) {
            const auto i = (offset+j)%(road.pts.size()-1);
            const auto a = road.pts[i], b = road.pts[i+1];
            if (glm::distance(a,b)<49.) continue;
            const auto mid = (a+b)*.5, side = glm::normalize(b-a);
            const double distance = road.halfCorridor()+16.;
            const auto key = rng::hash(seed,id,i);
            const auto front = glm::dvec2(-side.y,side.x) * (key%2 ? -1. : 1.);
            const auto c = mid - front*distance;
            if (!available(c,front,side,16.)) continue;
            const auto arc = arcLength(road,mid);
            if (std::any_of(net.viaducts.begin(),net.viaducts.end(),[&](const auto& v) {
                return v.road==id && (v.over(arc) || v.over(arc-24.) || v.over(arc+24.));
            })) continue;
            for (int n : {-1,1})
                sites.push_back({c+side*(n*12.),front,rng::hash(key,n),16.});
            break;
        }
    }
    return sites;
}

} // namespace town
