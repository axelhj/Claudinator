#pragma once

#include "esplanade.hpp"

namespace town::esplanade {

inline bool openStrip(const Block& block,const Road& self,const RoadNet& net) {
    const auto strip=block.envelope();
    for (std::size_t id=0;id<net.roads.size();++id) {
        const auto& other=net.roads[id];
        if (&other==&self || !net.near(id,strip.centre,strip.halfLength+32.)) continue;
        const double room=other.halfCorridor()+1.2;
        for (std::size_t i=1;i<other.pts.size();++i)
            if (strip.overlaps(other.pts[i-1],other.pts[i],room)) return false;
    }
    return true;
}

// Crossings, access links and roadside spurs are only final once a
// district is joined to its neighbours. Keep their turnarounds clear
// of planting. Narrow the obstructed stretches to ordinary collectors
// and preserve all junctions and the IDs of unrelated streets.
inline void clearApproaches(RoadNet& district,const RoadNet& regional) {
    std::vector<std::pair<std::size_t,std::vector<bool>>> filters;
    for (std::size_t id=0;id<district.roads.size();++id) {
        const auto& road=district.roads[id];
        if (!divided(road) || road.pts.size()<2) continue;
        std::vector<bool> keep(road.pts.size(),true);
        bool changed=false;
        for (std::size_t i=1;i<road.pts.size();++i) {
            const Block block(road.pts[i-1],road.pts[i],curbside(road));
            if (block.active() && (!openStrip(block,road,district) || !openStrip(block,road,regional))) {
                keep[i]=false;
                changed=true;
            }
        }
        if (changed) filters.emplace_back(id,std::move(keep));
    }
    std::vector<Road> extra;
    for (const auto& [id,keep]:filters) {
        auto& road=district.roads[id];
        const auto points=std::move(road.pts);
        const bool deadEnd=road.deadEnd;
        const double ordinary=road.sidewalk>3. ? 9. : kCentreStreet;
        std::size_t first=1;
        for (std::size_t end=2;end<=points.size();++end) {
            if (end<points.size() && keep[first]==keep[end]) continue;
            auto& part=first==1 ? road : extra.emplace_back(road);
            part.pts.assign(points.begin()+std::ptrdiff_t(first-1),points.begin()+std::ptrdiff_t(end));
            part.width=keep[first] ? width : ordinary;
            part.deadEnd=deadEnd && end==points.size();
            first=end;
        }
    }
    for (auto& road:extra) district.roads.push_back(std::move(road));
}

}
