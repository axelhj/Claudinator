#pragma once

#include "gen/junction_layout.hpp"

namespace gen::roadparts::stitch {

using Strip=WalkClearance::StripFace;
using Face=WalkClearance::Face;

inline float squared(glm::vec2 p) { return glm::dot(p,p); }
inline float area(glm::vec2 a,glm::vec2 b) { return a.x*b.y-a.y*b.x; }

struct Sample {
    float gap2=1.e9f;
    float height=0.f;
};

// Extend the local tangent plane just beyond the edge. For a banked
// or twisting strip use the tilt at the contact, not a single average
// inclination for the length of the road.
inline Sample project(const Strip& strip,glm::vec2 p) {
    const auto& q=strip.points;
    const auto& h=strip.levels;
    Sample best;
    bool inside=true;
    for (int i=0;i<4;++i) {
        const int j=(i+1)&3;
        const auto axis=q[j]-q[i], d=p-q[i];
        if (area(axis,d)<0.f) inside=false;
        const float span=squared(axis);
        if (span<1.e-10f) continue;
        const float t=std::clamp(glm::dot(d,axis)/span,0.f,1.f);
        const auto offset=d-axis*t;
        const float gap2=squared(offset);
        if (gap2>=best.gap2) continue;
        const int l=(i+3)&3,r=(j+1)&3;
        const auto across=glm::mix(q[l]-q[i],q[r]-q[j],t);
        const float rise=glm::mix(h[l]-h[i],h[r]-h[j],t);
        const float jac=area(axis,across);
        const float tilt=std::abs(jac)>.001f
            ? area(axis,offset)*(rise-glm::dot(axis,across)/span*(h[j]-h[i]))/jac : 0.f;
        const float limit=std::min(.28f,.18f*std::sqrt(gap2));
        best={gap2,glm::mix(h[i],h[j],t)+std::clamp(tilt,-limit,limit)};
    }
    if (!inside) return best;
    const int k=area(q[2]-q[0],p-q[0])<0.f ? 1 : 3;
    const float d=area(q[2]-q[0],q[k]-q[0]);
    if (std::abs(d)<1.e-7f) return best;
    const float u=area(p-q[0],q[k]-q[0])/d,v=area(q[2]-q[0],p-q[0])/d;
    return {0.f,h[0]+u*(h[2]-h[0])+v*(h[k]-h[0])};
}

struct Contact {
    const Mouth& mouth;
    std::vector<const Strip*> pavement;
    Contact(const Mouth& m,const PavementRange& through,const WalkClearance& clearance):mouth(m) {
        const float reach=m.overlap+m.blend+4.f;
        for (auto k=through.stripFirst;k<through.stripEnd;++k) {
            const auto& s=clearance.strips[k];
            if (!s.cap && squared(glm::clamp(m.node,s.lo,s.hi)-m.node)<reach*reach)
                pavement.push_back(&s);
        }
    }

    bool nearby(glm::vec2 lo,glm::vec2 hi) const {
        const float reach=mouth.overlap+mouth.blend;
        return squared(glm::clamp(mouth.node,lo,hi)-mouth.node)<reach*reach;
    }

    // A real underpass can be within a few horizontal centimetres of
    // the other route. Only fit roads on the same level.
    float tolerance() const { return mouth.shared ? 3.2f : mouth.alongside ? .38f : 1.15f; }

    Sample closest(glm::vec2 p,float y) const {
        Sample best{mouth.blend*mouth.blend,y};
        for (const auto* s:pavement) {
            if (squared(p-glm::clamp(p,s->lo,s->hi))>=best.gap2 ||
                y<s->low-tolerance() || y>s->high+tolerance()) continue;
            const auto probe=project(*s,p);
            if (probe.gap2<best.gap2 && std::abs(y-probe.height)<tolerance()) best=probe;
        }
        return best;
    }
};

inline void fit(Vertex& v,std::span<const Contact* const> active,float lift) {
    const auto p=WalkClearance::flat(v.pos);
    const float y=v.pos.y-lift;
    float weights=0.f,correction=0.f,peak=0.f;
    for (const auto* link:active) {
        const auto& m=link->mouth;
        // Both pass arms already share a continuous crossfall. Projecting
        // only one side a second time kinks the cut edge through the lane.
        if (m.surveyed) continue;
        const float radial=glm::distance(p,m.node);
        const float reach=m.overlap+m.blend;
        if (radial>=reach) continue;
        const auto sample=link->closest(p,y);
        const float f=1.f-glm::smoothstep(0.f,m.blend,std::sqrt(sample.gap2));
        const float strength=f*(1.f-glm::smoothstep(m.overlap,reach,radial));
        // At an actual cut match that exact edge, even if a second
        // intersection lies within the first one's approach apron.
        const float w=strength/(.001f+sample.gap2);
        peak=std::max(peak,strength);
        weights+=w;
        correction+=w*(sample.height-y);
    }
    if (weights>0.f) v.pos.y+=peak*correction/weights;
}

// A cut can introduce a T vertex on the unsplit edge of another
// triangle. Round that vertex toward the exterior of its source face.
// The distance is bounded by the local float precision, even on a
// four-million-metre chart. Leave original edges and corners alone.
inline void coverEdge(glm::vec3& vertex,glm::vec3 a,glm::vec3 b,glm::vec3 c) {
    const auto p=WalkClearance::flat(vertex);
    if (p==WalkClearance::flat(a) || p==WalkClearance::flat(b) || p==WalkClearance::flat(c)) return;
    const glm::dvec2 corners[]={WalkClearance::flat(a),WalkClearance::flat(b),WalkClearance::flat(c)};
    const glm::dvec2 q=p;
    const auto sign=glm::cross(b-a,c-a).y>0.f ? 1. : -1.;
    const glm::dvec2 unit=glm::abs(glm::vec2(std::nextafter(p.x,INFINITY),std::nextafter(p.y,INFINITY))-p);
    for (int i=0;i<3;++i) {
        const auto axis=corners[(i+1)%3]-corners[i];
        const auto n=sign*glm::dvec2(-axis.y,axis.x);
        const double inside=glm::dot(corners[i]-q,n);
        if (inside<=0. || inside>glm::dot(unit,glm::abs(n))*1.5) continue;
        const int d=std::abs(n.x)*unit.x>std::abs(n.y)*unit.y ? 0 : 1;
        float& x=d ? vertex.z : vertex.x;
        x=std::nextafter(float(q[d]+inside/n[d]),n[d]>0. ? INFINITY : -INFINITY);
    }
}

// Keep the original metric UVs where the boundary crosses paint and
// tyre tracks. Re-parameterise only folded or collapsed triangles.
inline bool finish(Vertex& a,Vertex& b,Vertex& c,bool horizontal,bool asphalt) {
    const auto x=b.pos-a.pos,y=c.pos-a.pos;
    const auto n=glm::cross(x,y);
    const float len=glm::length(n);
    if (len<1.e-6f) return false;
    // Successive coincident strip ends can leave a micron-wide shard
    // after float conversion. Its ill-conditioned normal is a tyre hazard.
    const auto longest=std::max({squared(WalkClearance::flat(x)),squared(WalkClearance::flat(y)),
                                 squared(WalkClearance::flat(y-x))});
    if (horizontal && n.y<=.000065f*std::sqrt(longest)) return false;
    a.normal=b.normal=c.normal=n/len;
    if (asphalt) {
        const float uvArea=std::abs(area(b.uv-a.uv,c.uv-a.uv));
        if (uvArea<.42f*std::abs(n.y) || uvArea>2.25f*std::abs(n.y)) {
            const auto axis=glm::normalize(WalkClearance::flat(
                squared(WalkClearance::flat(x))>squared(WalkClearance::flat(y)) ? x : y));
            for (auto* v:{&a,&b,&c}) {
                const auto p=WalkClearance::flat(v->pos-a.pos);
                v->uv={kJunctionUv+area(axis,p),glm::dot(axis,p)};
            }
        }
    }
    return true;
}

inline void cut(std::vector<Face>& faces,const Strip& s,glm::vec2 lo,glm::vec2 hi,
                float low,float high,float tolerance) {
    if (s.low>high+tolerance || s.high<low-tolerance ||
        s.lo.x>hi.x || s.lo.y>hi.y || s.hi.x<lo.x || s.hi.y<lo.y) return;
    for (auto i=faces.size();i-->0;) {
        if (!WalkClearance::subtract(s,faces[i],faces)) continue;
        if (i+1<faces.size()) faces[i]=std::move(faces.back());
        faces.pop_back();
    }
}

} // namespace gen::roadparts::stitch
