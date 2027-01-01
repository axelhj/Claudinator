#pragma once

#include "atlas_network.hpp"
#include "plan.hpp"
#include "mountain_grade.hpp"

namespace town::atlas {

inline void includeRoads(Network::Loaded& loaded,const Plan& plan) {
    const auto& f=plan.frame();
    if (!f.streaming) return;
    // Only copy the map polylines. A map survey can outlive a region's
    // simulation and the network worker may still be reading old tiles.
    std::map<Network::Tile,std::vector<Network::Link>> tiles;
    for (const auto& road:plan.roads().roads) {
        if (road.slip || !road.continental || road.pts.size()<2 || road.hood>=0 ||
            (road.kind!=RoadKind::Arterial && road.kind!=RoadKind::Highway && !mountainRoad(road))) continue;
        const auto& pts=road.pts;
        const auto key=town::province::cell((pts.front()+pts.back())*.5);
        auto& out=tiles[{f.id,key.x,key.y}];
        const bool high=road.highwayRoute();
        std::size_t start=0;
        for (std::size_t k=1;k<pts.size();++k) {
            const auto from=pts[start];
            if (k+1<pts.size() && glm::distance(from,pts[k])<490.) {
                // Bound simplification by sideways error. Never cut
                // across the apex of a tight bend on a secondary road.
                bool straight=true;
                for (auto i=start+1;i<=k && straight;++i)
                    straight=segmentDistance(pts[i],from,pts[k+1])<7.;
                if (straight) continue;
            }
            if (from!=pts[k]) out.push_back({from,pts[k],high ? Network::Highway : Network::Road,
                                              high || road.town<0});
            start=k;
        }
    }
    for (auto& [tile,roads]:tiles)
        loaded[tile]=std::make_shared<const std::vector<Network::Link>>(std::move(roads));
    while (loaded.size()>48) {
        auto old=std::find_if(loaded.begin(),loaded.end(),[&](const auto& v){return !tiles.contains(v.first);});
        if (old==loaded.end()) break;
        loaded.erase(old);
    }
}

} // namespace town::atlas
