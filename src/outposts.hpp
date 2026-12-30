#pragma once

#include "plan.hpp"
#include "province.hpp"
#include "parking_sites.hpp"
#include "rng.hpp"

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
    const auto nearbyLots = [&](glm::dvec2 c) -> std::shared_ptr<const LayoutTile> {
        const auto cell=layoutAt(c);
        if (!plan.roadLayout(cell)) {
            // A rural tile either publishes its own village, or countryLots
            // puts all cabins within 30 m of a road (including spurs).
            // Leave room for the largest lot's 27 m half-diagonal too.
            if (auto homes=plan.countryVillage(cell)) return homes;
            if (plan.countryRoads(c-180.,c+180.).roads.empty()) return {};
        }
        return plan.layout(cell);
    };
    const auto available = [&](glm::dvec2 c, glm::dvec2 front, glm::dvec2 right, double setback) {
        const double spacing=land.regional() || glm::length(c)>100000. ? 32000. : 10000.;
        for (const auto& other : sites) if (glm::distance(c,other.centre)<spacing) return false;
        if (glm::length(c)<11000. || layoutAt(c-52.)!=layoutAt(c+52.) ||
            plan.metro().district(c)!=District::Rural ||
            plan.onAirfield(c,1800.) || plan.onHarbour(c,640.) || plan.nearRail(c,80.) ||
            plan.waterReserved(c,45.) || land.shore(c)<85. || plan.land(c).cultivation>.48 ||
            plan.trackDistance(c,40.)<38. || glm::distance(c, farmAt(plan.seed(),c).site)<80.) return false;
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
        if (auto tile=nearbyLots(c))
            for (const auto& plot : tile->plots)
                if (glm::distance(c,plot.centre)<110.+glm::length(plot.size)*.5) return false;
        return true;
    };
    // Roads are stored by settlement. Shuffle the eligible frontages so
    // the first few districts cannot exhaust the whole region's allowance.
    std::vector<std::size_t> roads;
    for (std::size_t id=0;id<net.roads.size();++id) {
        const auto& road=net.roads[id];
        if (road.hood>=0 || road.slip || road.dirt || road.sidewalk>0. ||
            road.pts.size()<2 || !plan.roadHasAccess(id)) continue;
        if (road.kind==RoadKind::Arterial || (road.kind==RoadKind::Highway && road.continental))
            roads.push_back(id);
    }
    // Start with country roads. The least populated regions often have
    // only the intercity route, so allow its level, unbuilt verges too.
    const auto rank=[&](std::size_t id) {
        if (!land.regional()) return rng::hash(seed,id);
        const auto& path=net.roads[id].pts;
        return rng::hash(seed,int(path.front().x),int(path.front().y),int(path.back().x),int(path.back().y));
    };
    std::unordered_map<std::uint64_t,int> count;
    std::stable_sort(roads.begin(),roads.end(),[&](auto a,auto b){
        if (net.roads[a].kind!=net.roads[b].kind) return net.roads[a].kind==RoadKind::Arterial;
        return rank(a)<rank(b);
    });
    for (const auto id:roads) {
        if (!land.regional() && sites.size()>=96) break;
        const auto& road = net.roads[id];
        const auto offset=rank(id)%(road.pts.size()-1);
        const auto tries=land.regional() ? std::min<std::size_t>(road.pts.size()-1,32) : road.pts.size()-1;
        for (std::size_t j=0; j<tries; ++j) {
            const auto i = (offset+j)%(road.pts.size()-1);
            const auto a = road.pts[i], b = road.pts[i+1];
            if (glm::distance(a,b)<49.) continue;
            const auto mid = (a+b)*.5, side = glm::normalize(b-a);
            if (road.kind==RoadKind::Highway && glm::length(mid)<100000.) continue;
            const double distance = road.halfCorridor()+16.;
            const auto area=province::cell(mid);
            auto& quota=count[grid::pack(area.x,area.y)];
            if (land.regional() && (quota>=6 ||
                glm::any(glm::greaterThan(glm::abs(mid-province::centre(area)),glm::dvec2(province::span*.5-16050.))))) continue;
            const auto key = land.regional()?rng::hash(rank(id),i):rng::hash(seed,id,i);
            const auto front = glm::dvec2(-side.y,side.x) * (key%2 ? -1. : 1.);
            const auto c = mid - front*distance;
            if (!available(c,front,side,16.)) continue;
            const auto arc = arcLength(road,mid);
            if (std::any_of(net.viaducts.begin(),net.viaducts.end(),[&](const auto& v) {
                return v.road==id && (v.over(arc) || v.over(arc-24.) || v.over(arc+24.));
            })) continue;
            if (std::abs(surfaceHeight(land,net,int(id),mid)-land.ground(c+front*16.))>.85) continue;
            ++quota;
            for (int n : {-1,1})
                sites.push_back({c+side*(n*12.),front,rng::hash(key,n),16.});
            break;
        }
    }
    return sites;
}

} // namespace town
