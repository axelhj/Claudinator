#pragma once

#include "plan.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace town {

// Intersect the coast with the grid lines most nearly perpendicular to
// it. Along straight beaches the separation is 900 to 1273 metres.
inline constexpr double kBeachPlanePitch = 900.;
inline constexpr double kBeachRoll = 90.;
struct BeachPlane {
    glm::dvec3 position;
    glm::dvec2 heading;
};

inline bool beachRunClear(const Plan& plan, glm::dvec2 start, glm::dvec2 along) {
    const auto end = start + along*kBeachRoll;
    const auto across = glm::dvec2(-along.y,along.x);
    const auto& land = plan.island();
    const double height = land.ground(start);
    if (height < .79 || height > 1.65) return false;
    double previous = height;
    for (double d = -5.; d <= kBeachRoll; d += 5.) {
        const auto p = start + along*d;
        const double h = land.ground(p);
        if (h < .77 || h > 1.75 || std::abs(h-previous) > .14 ||
            plan.waterReserved(p,7.) || plan.nearRail(p,9.) || plan.onHarbour(p,9.) ||
            plan.onAirfield(p,9.)) return false;
        previous = h;
        for (const double side : {-5.,5.}) {
            const double edge = land.ground(p+side*across);
            if (edge < .72 || edge > 1.79 || std::abs(edge-h) > .29) return false;
        }
    }
    const auto lo = glm::min(start,end)-35., hi = glm::max(start,end)+35.;
    for (const auto& ref : plan.roadsNear(lo,hi).roads) {
        const auto& road = *ref.road;
        for (std::size_t i=1;i<road.pts.size();++i) {
            const auto a=road.pts[i-1], b=road.pts[i];
            const double clearance = road.halfCorridor()+10.;
            if (segmentDistance(a,start,end)<clearance || segmentDistance(b,start,end)<clearance ||
                segmentDistance(start,a,b)<clearance || segmentDistance(end,a,b)<clearance ||
                segmentCross(start,end,a,b)) return false;
        }
    }
    const auto first=grid::cellAt(lo.x,lo.y), last=grid::cellAt(hi.x,hi.y);
    for (int z=first.z;z<=last.z;++z) for (int x=first.x;x<=last.x;++x)
        for (const auto& ref : plan.plotsAt({x,z}).plots)
            if (segmentDistance(ref.plot->centre,start,end) < .5*glm::length(ref.plot->size)+8.) return false;
    return true;
}

inline std::optional<BeachPlane> beachPlane(const Plan& plan, glm::ivec2 cell) {
    const auto& land = plan.island();
    const auto centre = glm::dvec2(cell)*kBeachPlanePitch;
    for (int axis=0;axis<2;++axis) {
        glm::dvec2 half(0.);
        half[axis] = .5*kBeachPlanePitch;
        auto sea = centre-half, dry = centre+half;
        const bool flip = land.shore(sea)>0.;
        if (flip == (land.shore(dry)>0.)) continue;
        if (flip) std::swap(sea,dry);
        for (int i=0;i<12;++i) {
            const auto p = .5*(sea+dry);
            (land.shore(p)>0. ? dry : sea) = p;
        }
        const auto slope = [&](glm::dvec2 d) { return land.shore(dry+d)-land.shore(dry-d); };
        // Use the broader coastline to select the grid direction, then
        // use the actual bend under the wheels to aim the takeoff roll.
        if (axis != int(std::abs(slope({0.,300.}))>std::abs(slope({300.,0.})))) continue;
        const glm::dvec2 gradient(slope({50.,0.}),slope({0.,50.}));
        if (glm::length(gradient)<5.) continue;
        const auto inland = glm::normalize(gradient);
        const glm::dvec2 tangent(-inland.y,inland.x);
        if (land.ground(dry-inland*30.) >= 0.) continue;

        // Follow the local profile to dry sand. Its width varies from a
        // narrow strip at the foot of a hill to a broad, flat tidal beach.
        double low=0., high=180.;
        for (int i=0;i<9;++i) {
            const double mid=.5*(low+high);
            (land.ground(dry+inland*mid)<1.07 ? low : high) = mid;
        }
        for (double offset : {0.,-7.,7.}) {
            const auto p = dry+inland*(high+offset);
            if (!plan.bounds().contains(grid::cellAt(p.x,p.y))) continue;
            for (double sign : {1.,-1.}) {
                const auto along = tangent*sign;
                if (beachRunClear(plan,p,along))
                    return BeachPlane{{p.x,land.ground(p),p.y},along};
            }
        }
    }
    return {};
}

} // namespace town
