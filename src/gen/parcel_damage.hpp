#pragma once

#include "gen/parcel_geometry.hpp"

namespace gen::parcel {

inline float perimeter(Footprint bounds,town::Outline outline) {
    if (!outline.angular()) return 2.f*(bounds.size().x+bounds.size().y);
    float length=0.f;
    const auto ring=outline.ring(bounds.min,bounds.max);
    for (int i=0;i<ring.count;++i) length+=glm::length(ring[i]-ring.next(i));
    return length;
}

inline float deckArea(Footprint bounds,town::Outline outline,float rim) {
    if (!outline.angular()) {
        const auto size=glm::max(glm::vec2(0),bounds.size()-2.f*rim);
        return size.x*size.y;
    }
    const auto r=inset(outline.ring(bounds.min,bounds.max),rim);
    float area=0.f;
    for (int i=1;i+1<r.count;++i) {
        const auto a=r[i]-r[0],b=r[i+1]-r[0];
        area+=b.x*a.y-b.y*a.x;
    }
    return area*.5f;
}

// A distant air round uses the same wall planes as the convex Jolt
// shell at street level. The broad phase already clipped the height.
inline bool clipRay(town::Outline outline,glm::dvec2 half,glm::dvec2 start,glm::dvec2 step,
                    double& enter,double& leave) {
    const auto r=outline.ring(-half,half);
    for (int i=0;i<r.count;++i) {
        const auto a=r[i],edge=r.next(i)-a;
        const glm::dvec2 normal(-edge.y,edge.x);
        const auto gap=glm::dot(start-a,normal),change=glm::dot(step,normal);
        if (std::abs(change)<1.e-10) {
            if (gap>0) return false;
        } else if (change<0) enter=std::max(enter,-gap/change);
        else leave=std::min(leave,-gap/change);
        if (enter>leave) return false;
    }
    return true;
}

} // namespace gen::parcel
