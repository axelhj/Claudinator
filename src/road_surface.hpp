#pragma once
#include "plan.hpp"
#include "parking_sites.hpp"
#include "rural_surface.hpp"
namespace town {
inline bool pavedForDriving(const Plan& plan, glm::dvec3 at) {
    const glm::dvec2 p(at.x, at.z);
    // The airport pad also contains grass. Use the same runway, apron,
    // hangar lane and taxiway polygons that the renderer actually paves.
    if (plan.onAirfield(p,.4))
        for (const auto& field:plan.airfields())
            if (std::abs(field.height-at.y)<3. && field.paved(p,.4)) return true;
    const auto cell = grid::cellAt(p.x, p.y);
    for (const auto& ref : plan.roadsNear(cell, 12).roads) {
        const auto& road = *ref.road;
        if (road.dirt) continue;
        for (std::size_t k = 1; k < road.pts.size(); ++k)
            if (segmentDistance(p, road.pts[k-1], road.pts[k]) <= road.width * .5 + .4) {
                const auto& net=plan.roads();
                const bool permanent=ref.seedId<net.roads.size() && &net.roads[ref.seedId]==&road;
                const double y=permanent ? surfaceHeight(plan.island(),net,int(ref.seedId),p) :
                    road.grade ? road.gradeAt(arcLength(road,p)) : roadHeight(plan.island(),p);
                if (std::abs(y - at.y) < 3) return true;
            }
    }
    constexpr double reach=kTrackHalf+.4;
    for (const Track& track:plan.tracksIn(p-reach,p+reach)) {
        if (glm::any(glm::lessThan(p,track.lo-reach)) || glm::any(glm::greaterThan(p,track.hi+reach))) continue;
        if (dirtTrack(plan,track) || plan.metro().tile(layoutAt(p))) continue;
        for (std::size_t k=1;k<track.pts.size();++k)
            if (segmentDistance(p,track.pts[k-1],track.pts[k])<=reach) return true;
    }
    const auto lots = plan.plotsAt(cell);
    for (const auto& ref : lots.plots) {
        const auto& lot = *ref.plot;
        if (lot.parking == ParkingUse::None) continue;
        const auto delta = p - lot.centre, half = parkingHalf(lot);
        if (std::abs(glm::dot(delta, lot.right())) <= half.x &&
            std::abs(glm::dot(delta, lot.front)) <= half.y) return true;
    }
    return false;
}
}                   
