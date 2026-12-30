#pragma once

#include "gen/parcel_geometry.hpp"

namespace gen::parcel {

// Divide around stairs, atria or a blast hole before clipping each solid
// strip to the actual edge beams. All clips stay in building-local metres.
inline std::vector<Footprint> floorSections(Footprint bounds,const std::vector<Footprint>& holes) {
    std::vector<Footprint> pieces{bounds};
    for (const auto& hole:holes) {
        std::vector<Footprint> next;
        for (const auto& a:pieces) {
            const auto lo=glm::max(a.min,hole.min),hi=glm::min(a.max,hole.max);
            if (glm::any(glm::greaterThanEqual(lo,hi))) {
                next.push_back(a);
                continue;
            }
            next.push_back({a.min,{lo.x,a.max.y}});
            next.push_back({{hi.x,a.min.y},a.max});
            next.push_back({{lo.x,a.min.y},{hi.x,lo.y}});
            next.push_back({{lo.x,hi.y},{hi.x,a.max.y}});
        }
        pieces=std::move(next);
    }
    return pieces;
}

// Intersect a convex perimeter of at most seven points with a rectangle.
// Each half-plane can add at most one vertex.
struct Cut {
    std::array<glm::vec2,Ring::capacity+4> v{};
    int count=0;

    void push(glm::vec2 p) {
        if (count && glm::distance(v[std::size_t(count-1)],p)<.00025f) return;
        v[std::size_t(count++)]=p;
    }

    void trim(int axis,float line,float sign) {
        if (count<3) return;
        Cut next;
        auto prev=v[std::size_t(count-1)];
        float a=(prev[axis]-line)*sign;
        for (int i=0;i<count;++i) {
            const auto q=v[std::size_t(i)];
            const float b=(q[axis]-line)*sign;
            if ((a<0)!=(b<0)) {
                auto p=glm::mix(prev,q,a/(a-b));
                p[axis]=line;
                next.push(p);
            }
            if (b>=0) next.push(q);
            prev=q;
            a=b;
        }
        if (next.count>1 && glm::distance(next.v[0],next.v[std::size_t(next.count-1)])<.00025f) --next.count;
        *this=next;
    }
};

inline Cut clip(const Ring& outline,Footprint box) {
    Cut result;
    if (box.size().x<.01f || box.size().y<.01f) return result;
    for (auto v:outline) result.push(v);
    result.trim(0,box.min.x,1);
    result.trim(0,box.max.x,-1);
    result.trim(1,box.min.y,1);
    result.trim(1,box.max.y,-1);
    return result;
}

} // namespace gen::parcel
