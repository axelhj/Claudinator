#pragma once

#include "district_polygon.hpp"
#include "layout.hpp"
#include "street_setback.hpp"

#include <algorithm>
#include <vector>

namespace town::blocks {

template<class Survey>
bool court(const Survey& survey,LayoutTile& tile,int owner,std::vector<Road>& streets) {
    auto h=tile.hoods[owner];
    if (h.districtGroup || h.oldTown || h.avenue || h.site!=PublicSite::None ||
        h.zone==grid::Zone::Industrial || tile.use==District::Industrial) return false;
    const auto& land=survey.plan.island();
    const auto seed=land.seed();
    Rng r(rng::hash(Polygon::seed(h,seed),0x6A7E));
    if (!r.chance(h.suburb ? .34f : .45f)) return false;
    const auto edge=glm::abs(h.centre-survey.origin-kLayoutSize*.5);
    double radius=std::min<double>(r.uniform(199.f,235.f),kLayoutSize*.5-29.-std::max(edge.x,edge.y));
    for (std::size_t i=1;i<tile.hoods.size();++i)
        if (int(i)!=owner) radius=std::min(radius,glm::distance(h.centre,tile.hoods[i].centre)*.5-33.);
    if (radius<164.) return false;
    h.centreReach=radius;
    h.polygonSides=std::uint8_t(3+r.below(3));
    h.density=std::max(h.density,h.suburb ? .98f : 1.08f);
    const Polygon ring(h,seed);
    for (int i=0;i<ring.count;++i) {
        const auto corner=ring.outer[i].corner;
        if (survey.owner(corner,0)!=owner) return false;
        // A through route may cross this district. Keep it away from
        // the actual corners where two pavements and a shopfront meet.
        for (const auto& road:tile.streets.roads)
            for (std::size_t k=1;k<road.pts.size();++k)
                if (segmentDistance(corner,road.pts[k-1],road.pts[k])<road.halfCorridor()+23.) return false;
    }
    const auto route=[&](auto a,auto b,auto c,bool outer) {
        if (!survey.clear(a) || !survey.clear(b) || !survey.clear(c) ||
            survey.route({a,land.ground(a),owner},{c,land.ground(c),owner},0,Polygon::corridor)!=owner)
            return false;
        streets.push_back({outer ? RoadKind::Collector : RoadKind::Street,Polygon::width,Polygon::sidewalk,
                           owner,false,{a,b,c},0,h.town});
        return true;
    };
    if (!ring.eachStreet(route)) {
        streets.clear();
        return false;
    }
    tile.hoods[owner]=h;
    return true;
}

} // namespace town::blocks
