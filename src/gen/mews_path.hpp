#pragma once

#include "gen/placement.hpp"
#include "grid.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen::mews {

inline constexpr float kSide=1.54f;
inline constexpr float kHalfWidth=1.08f;
inline constexpr float kClearance=1.19f;
inline constexpr float kMinRun=6.2f,kMaxGap=7.8f;

// The two houses have different addresses and face opposite streets.
// The middle axis bisects their rear faces, including where the plots
// lie on streets which aren't quite parallel. Keep this in cell space.
struct Path {
    glm::vec2 along,across;
    glm::vec2 half; // width each side of the centre at the ends
    float first,last; // lengthwise extent of the walls together
    std::array<glm::vec2,4> line; // kerb, turn, turn, kerb

    glm::vec2 at(float distance) const { return line[1]+along*distance; }

    float halfWidth(float s) const {
        return glm::mix(half.x,half.y,glm::clamp((s-first)/(last-first),0.f,1.f));
    }

    bool covers(glm::vec2 q,float radius) const {
        const auto d=q-line[1];
        const float s=glm::dot(d,along);
        if (s>=first-radius && s<=last+radius && std::abs(glm::dot(d,across))<=halfWidth(s)+radius)
            return true;
        for (int i=0;i<3;++i) {
            const auto v=line[i+1]-line[i];
            const float s=glm::clamp(glm::dot(v,q-line[i])/glm::dot(v,v),0.f,1.f);
            const auto delta=q-(line[i]+v*s);
            if (glm::dot(delta,delta)<(radius+kHalfWidth)*(radius+kHalfWidth)) return true;
        }
        return false;
    }
};

inline glm::vec2 right(const Placement& p) { return {p.forward.y,-p.forward.x}; }
inline glm::vec2 local(const Placement& p,glm::vec2 point) {
    const auto d=point-p.centre;
    return {glm::dot(d,right(p)),glm::dot(d,p.forward)};
}

// Take a section normal to the lane, out to the actual rear of a house.
inline float wall(const Placement& p,glm::vec2 point,glm::vec2 axis) {
    return (p.footprint.min.y-glm::dot(point-p.centre,p.forward))/glm::dot(axis,p.forward);
}

inline Path path(const Placement& a,const Placement& b,int hand) {
    Path route;
    const auto across=glm::normalize(a.forward-b.forward);
    const auto along=glm::vec2(across.y,-across.x)*float(-hand);
    route.along=along;
    route.across=across;
    const auto at=.5f*(a.centre+b.centre);
    const auto mid=at+across*(.5f*(wall(a,at,across)+wall(b,at,across)));
    route.first=-1.e6f;
    route.last=1.e6f;
    const auto arm=[&](const Placement& p,int gate,int bend) {
        const auto side=right(p);
        const auto rear=p.centre+p.forward*p.footprint.min.y;
        const float u=glm::dot(rear-mid,along),d=glm::dot(side,along);
        const float x=p.footprint.min.x*d,y=p.footprint.max.x*d;
        route.first=std::max(route.first,u+std::min(x,y));
        route.last=std::min(route.last,u+std::max(x,y));
        const float edge=hand<0 ? p.footprint.min.x-kSide : p.footprint.max.x+kSide;
        const auto mouth=p.centre+side*edge+p.forward*(p.walk.gate.y+p.walk.verge-.08f);
        route.line[gate]=mouth;
        route.line[bend]=mouth+p.forward*(glm::dot(mid-mouth,across)/glm::dot(p.forward,across));
    };
    arm(a,0,1);
    arm(b,3,2);
    const float start=glm::dot(route.line[1]-mid,along);
    route.first-=start;
    route.last-=start;
    route.half={wall(a,route.at(route.first),across),wall(a,route.at(route.last),across)};
    return route;
}

inline bool suitable(const Path& route,const Placement& a,const Placement& b) {
    if (route.last-route.first<kMinRun || std::abs(a.base-b.base)>1.65f ||
        std::min(route.half.x,route.half.y)<1.39f || std::max(route.half.x,route.half.y)>kMaxGap*.5f)
        return false;
    for (auto v:route.line)
        if (std::min(v.x,v.y)<3.f || std::max(v.x,v.y)>grid::kCellSize-3.) return false;
    return true;
}

inline bool intersects(glm::vec2 a,glm::vec2 b,glm::vec2 half) {
    if (glm::any(glm::greaterThan(glm::abs(a+b)*.5f,half+glm::abs(a-b)*.5f))) return false;
    const auto v=b-a;
    return std::abs(v.x*a.y-v.y*a.x)<=half.x*std::abs(v.y)+half.y*std::abs(v.x);
}

inline bool touches(const Path& route,const Placement& p,Footprint box,float radius) {
    const auto half=box.size()*.5f+radius;
    const auto centre=box.centre();
    auto a=local(p,route.line[0])-centre;
    for (int i=1;i<4;++i) {
        const auto b=local(p,route.line[i])-centre;
        if (intersects(a,b,half)) return true;
        a=b;
    }
    return false;
}

} // namespace gen::mews
