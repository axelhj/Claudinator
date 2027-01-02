#pragma once

#include "gen/placement.hpp"

#include <cmath>

namespace gen {

constexpr double kMinHouseArea=35.;
constexpr double kMinApartmentArea=60.;

inline double minimumFootprint(const Placement& p) {
    if (p.cottage || p.type==BuildingType::Shed) return 0.;
    if (p.apartments || p.rowFloors || p.type==BuildingType::Loft || p.type==BuildingType::HighRise)
        return kMinApartmentArea;
    return kMinHouseArea;
}

// Ground area in local metres. The triangular ends and cut corners of
// irregular sites cannot count towards a building's usable footprint.
inline double footprintArea(const Placement& p) {
    const auto& f=p.footprint;
    if (!p.outline.angular()) return (double(f.max.x)-f.min.x)*(double(f.max.y)-f.min.y);
    const auto ring=p.outline.ring(f.min,f.max);
    double twice=0.;
    for (int i=0;i<ring.count;++i) {
        const auto a=ring[i], b=ring.next(i);
        twice+=double(a.x)*b.y-double(a.y)*b.x;
    }
    return .5*std::abs(twice);
}

inline bool meetsMinimumFootprint(const Placement& p) {
    return footprintArea(p)>=minimumFootprint(p);
}

// Project the house and its porch onto the lot axes. Keep the requested
// yaw and offset when there is space. Otherwise centre the protruding
// side inside the boundary, reducing yaw only if it cannot fit at all.
inline bool positionHouse(Placement& p,glm::vec2 half,Rng& r) {
    const float yaw=r.uniform(-.06f,.06f), slide=r.uniform(-.8f,.8f);
    const auto mid=p.footprint.centre(), radius=p.footprint.size()*.5f;
    for (float a:{yaw,yaw*.5f,0.f}) {
        const float c=std::cos(a), s=std::sin(a);
        const auto room=half-c*radius-std::abs(s)*glm::vec2(radius.y,radius.x);
        if (room.x<0.f || room.y<0.f) continue;
        const glm::vec2 offset(c*mid.x-s*mid.y,s*mid.x+c*mid.y);
        const auto target=offset+glm::vec2(c,s)*slide;
        const auto front=p.forward;
        p.forward={c*front.x-s*front.y,s*front.x+c*front.y};
        if (glm::all(glm::lessThanEqual(glm::abs(target),room))) {
            p.centre+=glm::vec2(p.forward.y,-p.forward.x)*slide;
        } else {
            const auto margin=glm::max(room-.02f,glm::vec2(0.f));
            const auto shift=glm::clamp(target,-margin,margin)-offset;
            p.centre+=glm::vec2(front.y,-front.x)*shift.x+front*shift.y;
        }
        return true;
    }
    return false;
}

}
