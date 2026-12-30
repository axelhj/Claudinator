#pragma once
#include "plan.hpp"
#include "parking_sites.hpp"
#include "junction.hpp"

namespace gen {
inline std::uint64_t stationSeed(const town::Plan& plan,const town::RoadStop& site) {
    if (!plan.frame().streaming) return rng::hash(plan.seed(),0xFE12,site.road,site.segment);
    const town::JunctionKey at(site.centre);
    return rng::hash(plan.seed(),0xFE12,at.x,at.z);
}

inline bool siteFree(const town::Plan& plan,const town::RoadStop& site,grid::CellCoord c) {
    const auto view=plan.roadsNear(site.centre-62.,site.centre+62.);
    for(const auto& ref:view.roads)
        if(ref.seedId>=plan.roads().roads.size() &&
           !town::footprintClearOfRoad(site.centre,site.front,{44.,24.},*ref.road)) return false;
    for(int dz=-1;dz<=1;++dz) for(int dx=-1;dx<=1;++dx) {
        const auto plots=plan.plotsAt({c.x+dx,c.z+dz});
        for(const auto& ref:plots.plots)
            if(site.contains(ref.plot->centre,.5*glm::length(ref.plot->size)+3.)) return false;
    }
    return true;
}

inline bool stopClear(const town::Plan& plan,const town::RoadStop& site,grid::CellCoord c) {
    if(site.fallbackFor>=0) {
        const auto& stops=plan.stops();
        for(int i=site.fallbackFor;i<int(stops.size());++i) {
            const auto& other=stops[i];
            if(other.centre==site.centre) break;
            if(i!=site.fallbackFor && other.fallbackFor!=site.fallbackFor) break;
            if(siteFree(plan,other,grid::cellAt(other.centre.x,other.centre.y))) return false;
        }
    }
    return siteFree(plan,site,c);
}

inline std::vector<const town::RoadStop*> activeStops(const town::Plan& plan,grid::CellCoord cell,double reach) {
    std::vector<const town::RoadStop*> result;
    const auto lo=grid::cellOrigin(cell),hi=lo+grid::kCellSize;
    for(const auto& site:plan.stops()) {
        const auto p=site.centre;
        if(glm::distance(p,glm::clamp(p,lo,hi))>reach) continue;
        if(stopClear(plan,site,grid::cellAt(p.x,p.y))) result.push_back(&site);
    }
    return result;
}
}
