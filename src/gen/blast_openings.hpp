#pragma once

#include "gen/interior.hpp"
#include "gen/parcel_geometry.hpp"

#include <algorithm>
#include <cmath>

namespace gen::blast {

// The steel edge beam carries the remaining facade and a narrow rim.
inline constexpr float rim=.82f;
inline constexpr float slabDepth=.16f, capLift=.006f;
inline constexpr Surface charred{Material::Concrete,{.116f,.099f,.082f}};
inline constexpr Surface scorchedDeck{Material::Concrete,{.24f,.212f,.181f}};

// Local coordinates keep the concrete grain fixed when the streamed
// quad is replaced by a detailed slab split around the stairs.
inline void finishDeck(Vertex& v) {
    v.material=std::uint32_t(Material::Concrete);
    v.color=v.normal.y>.5f ? scorchedDeck.tint : charred.tint;
    if (std::abs(v.normal.y)>.5f) v.uv={v.pos.x,-v.normal.y*v.pos.z};
}

struct Opening {
    Frame frame;
    float wallWidth,depth,lo,hi,height;
    glm::vec2 mitre{};

    glm::vec2 clear(float back) const {
        return {std::max(lo,back*mitre.x),std::min(hi,wallWidth-back*mitre.y)};
    }
};

// Use the real storey perimeter, including upper tower setbacks, the
// industrial office wing and the adjoining tall production hall.
inline void exposures(std::vector<Opening>& out,Footprint box,float base,float top,const fire::Breach& b,
                      town::Outline outline={}) {
    const float y=std::max(base,b.bottom),height=std::min(top,b.top)-y;
    if (height<.55f) return;
    const auto walls=parcel::walls(box,outline,y);
    for (int i=0;i<walls.count;++i) {
        const auto& [f,w]=walls[i];
        const auto d=b.hit-f.origin;
        const float across=glm::dot(d,f.out),x=glm::dot(d,f.right);
        if (std::abs(across)>=b.radius) continue;
        const float half=std::sqrt(std::max(0.f,b.radius*b.radius-across*across));
        const float depth=f.out.z==0.f ? box.size().x : box.size().y;
        Opening edge{f,w,depth,std::max(0.f,x-half),std::min(w,x+half),height};
        if (edge.hi-edge.lo<.48f) continue;
        if (outline.angular()) edge.mitre=parcel::mitreRuns(outline.ring(box.min,box.max),i);
        // A second hit through the same bay should leave one opening with
        // no duplicate jambs or dangling sheet fragments across the middle.
        for (auto it=out.begin();it!=out.end();) {
            if (it->frame.origin==f.origin && it->frame.out==f.out && it->height==height &&
                it->hi>=edge.lo && it->lo<=edge.hi) {
                edge.lo=std::min(it->lo,edge.lo);
                edge.hi=std::max(it->hi,edge.hi);
                it=out.erase(it);
            } else ++it;
        }
        out.push_back(edge);
    }
}

template<class Emit>
inline void columns(const Opening& o,Emit emit) {
    const auto span=o.clear(.53f);
    if (span.y-span.x<=.34f) return;
    emit(span.x+.17f);
    emit(span.y-.17f);
    // Retain a central bay between the two nearest steel posts.
    const float mid=(span.x+span.y)*.5f;
    for (float offset=3.2f;offset<(span.y-span.x)*.5f-1.6f;offset+=6.4f) {
        emit(mid-offset);
        emit(mid+offset);
    }
}

// Collision-only boxes in the same frame and at the same offsets as the
// exposed I-beams. The streamed exterior supplies the detailed flanges.
template<class Emit>
inline void supportColumns(const InteriorPlan& p,int level,Emit emit) {
    const auto& floor=p.floors[level];
    std::vector<Opening> edges;
    for (const auto& b:p.breaches) {
        if (b.glassOnly || b.bottom!=floor.base || b.top!=floor.top) continue;
        exposures(edges,floor.bounds,floor.base,floor.top,b,p.outline);
        if (p.hall && p.hall->officeFace>=0)
            exposures(edges,p.hall->bounds,0,p.hall->height,b);
    }
    for (const auto& edge:edges) columns(edge,[&](float x) { emit(edge,x); });
}

template<class Emit>
inline void supports(const InteriorPlan& p,int level,Emit emit) {
    supportColumns(p,level,[&](const Opening& edge,float x) {
        const auto a=edge.frame.at(x-.14f,0,-.48f);
        const auto b=edge.frame.at(x+.14f,edge.height-.18f,-.11f);
        emit(glm::min(a,b),glm::max(a,b));
    });
}

} // namespace gen::blast
