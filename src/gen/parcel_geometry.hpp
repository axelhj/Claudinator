#pragma once

#include "gen/building.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen::parcel {

using Ring=town::ParcelRing<float>;

// Convexity makes the four corners of an inscribed rectangle a sufficient
// test for the fit of a stair run, its landings, or a rectangular room.
// Retain half of the oblique cut on each axis instead of abandoning the
// whole strip of useful floor beside a chamfer.
inline Footprint core(Footprint box,town::Outline outline) {
    using town::Profile;
    if (!outline.angular()) return box;
    const auto r=outline.ring(box.min,box.max);
    if (outline.shape==Profile::Triangle) {
        const float span=.529f;
        const auto rear=glm::mix(r[2],r[0],span);
        return {rear,{glm::mix(r[2],r[1],span).x,box.max.y}};
    }
    if (outline.curved())
        return {{std::max(r[0].x,r[6].x),std::max(r[2].y,r[6].y)},
                {std::min(r[1].x,r[2].x),box.max.y}};
    if (outline.frontCut()) return {{r[0].x,box.min.y},{r[1].x,box.max.y}};
    if (outline.shape==Profile::Bevel) {
        if (outline.tilt<16) box.max.x=(r[2].x+r[r.count-2].x)*.5f;
        else box.min.x=(r[3].x+r[r.count-1].x)*.5f;
        box.min.y=std::max(r[2].y,r[r.count-1].y)*.5f+box.min.y*.5f;
        return box;
    }
    return {{std::max(r[0].x,r[3].x),box.min.y},{std::min(r[1].x,r[2].x),box.max.y}};
}

inline bool inside(Footprint bounds,town::Outline outline,glm::vec2 q,float clearance=0) {
    if (!outline.angular()) return q==glm::clamp(q,bounds.min+clearance,bounds.max-clearance);
    return outline.ring(bounds.min,bounds.max).contains(q,clearance);
}

inline glm::vec2 nearestEdge(Footprint box,town::Outline outline,glm::vec2 q) {
    const auto ring=outline.ring(box.min,box.max);
    auto point=ring[0];
    float distance=glm::dot(q-point,q-point);
    for (int i=0;i<ring.count;++i) {
        const auto v=ring.next(i)-ring[i],d=q-ring[i];
        const auto a=ring[i]+v*glm::clamp(glm::dot(d,v)/glm::dot(v,v),0.f,1.f);
        const float gap=glm::dot(a-q,a-q);
        if (gap<distance) {
            distance=gap;
            point=a;
        }
    }
    return point;
}

inline float distance(Footprint box,town::Outline outline,glm::vec2 q) {
    if (!outline.angular()) return glm::distance(q,glm::clamp(q,box.min,box.max));
    return inside(box,outline,q) ? 0.f : glm::distance(q,nearestEdge(box,outline,q));
}

inline glm::vec2 normal(glm::vec2 v) { return glm::normalize(glm::vec2(-v.y,v.x)); }
inline glm::vec3 at(glm::vec2 p,float y) { return {p.x,y,p.y}; }

// Tangential setback at each end of the edge per metre of depth.
// It also applies to supports and broken slab ends near an acute corner.
inline glm::vec2 mitreRuns(const Ring& r,int i) {
    const auto n=normal(r.next(i)-r[i]);
    const auto run=[&](glm::vec2 edge) {
        const float dot=glm::dot(n,normal(edge));
        return std::sqrt(std::max(0.f,1.f-dot)/std::max(.01f,1.f+dot));
    };
    return {run(r[i]-r[i ? i-1 : r.count-1]),run(r[(i+2)%r.count]-r.next(i))};
}

// Move a ring inwards perpendicular to its walls. Shared mitres close
// the coping and fascia around acute as well as obtuse corners.
inline Ring inset(const Ring& r,float width) {
    Ring out=r;
    auto previous=normal(r[0]-r[r.count-1]);
    for (int i=0;i<r.count;++i) {
        const auto current=normal(r.next(i)-r[i]);
        out.vertices[std::size_t(i)]-=width*(previous+current)/(1.f+glm::dot(previous,current));
        previous=current;
    }
    return out;
}

struct Walls {
    std::array<Wall,Ring::capacity> edges;
    int count=0;
    const Wall* begin() const { return edges.data(); }
    const Wall* end() const { return begin()+count; }
    const Wall& operator[](std::size_t i) const { return edges[i]; }
};

inline Walls walls(Footprint box,town::Outline outline,float y) {
    Walls out;
    if (!outline.angular()) {
        const auto regular=footprintWalls(box.min,box.max,y);
        std::copy(regular.begin(),regular.end(),out.edges.begin());
        out.count=4;
        return out;
    }
    const auto r=outline.ring(box.min,box.max);
    out.count=r.count;
    for (int i=0;i<r.count;++i) {
        const auto direction=r.next(i)-r[i];
        const float width=glm::length(direction);
        const auto u=direction/width;
        out.edges[std::size_t(i)]={{at(r[i],y),at(u,0),{0,1,0},{-u.y,0,u.x}},width};
    }
    return out;
}

template<class Points>
void cap(MeshBuilder& m,const Points& poly,int n,float y,bool up=true) {
    for (int i=2;i<n;++i) {
        const auto a=poly[0],b=poly[up ? i-1 : i],c=poly[up ? i : i-1];
        const auto uv=[&](glm::vec2 p){return glm::vec2(p.x,up ? -p.y : p.y);};
        m.tri(at(a,y),at(b,y),at(c,y),uv(a),uv(b),uv(c));
    }
}

template<class Points>
void prism(MeshBuilder& m,const Points& poly,int n,float bottom,float top) {
    if (n<3) return;
    cap(m,poly,n,top);
    cap(m,poly,n,bottom,false);
    for (int i=0;i<n;++i) {
        const auto a=poly[i],b=poly[(i+1)%n];
        const float w=glm::length(b-a);
        m.quad(at(a,bottom),at(b,bottom),at(b,top),at(a,top),{0,bottom},{w,bottom},{w,top},{0,top});
    }
}

inline void belt(MeshBuilder& m,const Ring& outer,const Ring& inner,float low,float high) {
    for (int i=0;i<outer.count;++i) {
        const auto a=outer[i],b=outer.next(i),c=inner.next(i),d=inner[i];
        const float w=glm::length(b-a);
        m.quad(at(a,low),at(b,low),at(b,high),at(a,high),{0,low},{w,low},{w,high},{0,high});
        m.quad(at(c,low),at(d,low),at(d,high),at(c,high),{0,low},{w,low},{w,high},{0,high});
        m.quad(at(a,high),at(b,high),at(c,high),at(d,high),a,b,c,d);
        m.quad(at(b,low),at(a,low),at(d,low),at(c,low),b,a,d,c);
    }
}

} // namespace gen::parcel
