#pragma once

#include "mesh.hpp"
#include "rng.hpp"
#include "gen/placement.hpp"

#include <algorithm>
#include <array>

namespace gen::parcel::alley {

// Roll cloth between two façades. The hems and narrow colour stripes
// follow the same hanging curve. Keep both sides for balcony views.
inline void canvas(MeshBuilder& m,glm::vec3 a,glm::vec3 b,glm::vec3 along,
                   float width,std::uint64_t seed,int lod,glm::vec3 farAlong={}) {
    if (farAlong==glm::vec3(0)) farAlong=along;
    constexpr glm::vec3 sail{.985f,.905f,.751f};
    constexpr std::array<glm::vec3,5> thread{{
        {.628f,.288f,.179f},{.258f,.453f,.469f},{.859f,.604f,.238f},
        {.484f,.555f,.304f},{.621f,.267f,.227f}}};
    const auto warp=thread[seed%thread.size()];
    const float fall=std::min(.455f,glm::distance(a,b)*.079f);
    const int steps=lod ? 3 : 6;
    const auto sample=[&](float t,float x) {
        const auto centre=glm::mix(a,b,t)+glm::mix(along,farAlong,t)*(width*(x-.5f));
        const float slack=4.f*t*(1.f-t);
        return centre-glm::vec3(0,fall*slack,0);
    };
    const auto strip=[&](float left,float right,glm::vec3 tint) {
        for (int k=0;k<steps;++k) {
            const float p=float(k)/steps,q=float(k+1)/steps;
            const auto v0=sample(p,left),v1=sample(p,right),v2=sample(q,right),v3=sample(q,left);
            const glm::vec2 s0(left,p),s1(right,p),s2(right,q),s3(left,q);
            m.surface={Material::Cloth,tint};
            m.quad(v0,v1,v2,v3,s0,s1,s2,s3);
            m.quad(v0,v3,v2,v1,s0,s3,s2,s1);
        }
    };
    if (lod) strip(0,1,glm::mix(sail,warp,.29f));
    else {
        const float edge=std::min(.19f,.43f/width);
        strip(0,edge,warp);
        strip(edge,edge+.036f,glm::mix(sail,warp,.47f));
        strip(edge+.036f,.964f-edge,sail);
        strip(.964f-edge,1.f-edge,glm::mix(sail,warp,.47f));
        strip(1.f-edge,1.f,warp);
    }
    const auto rail=[&](glm::vec3 p,glm::vec3 q,glm::vec3 axis) {
        const auto across=glm::cross(glm::vec3(0,1,0),axis);
        const auto toward=across*(glm::dot(q-p,across)>0 ? .042f : -.042f);
        const auto d=axis*(width*.5f+.09f);
        m.surface={Material::Aluminum,{.156f,.163f,.149f}};
        m.beam(p-d,p+d,toward,{0,.056f,0});
    };
    rail(a,b,along);
    rail(b,a,farAlong);
}

inline bool shaded(const Placement& front,bool desert) {
    if (front.outline.curved()) return false;
    const auto cut=desert ? 58u : front.mediterranean ? 36u : 0u;
    return cut && rng::hash(front.seed,0x0F27)%100<cut;
}

inline void courtyardShade(MeshBuilder& m,const Placement& front,const Placement& back,int lod) {
    const auto key=rng::hash(front.seed,0xCAC4);
    // Keep the pendant wire on the other half. The central shop sign
    // remains visible from both ends of a wider lane.
    const auto r=front.outline.ring(front.footprint.min,front.footprint.max);
    const float span=std::min(r[2].x-r[3].x,back.footprint.size().x);
    const float width=std::min(4.6f,span*.312f);
    const float x=span*(key%2 ? -.235f : .235f);
    const glm::vec2 along(front.forward.y,-front.forward.x);
    const auto a=front.centre+along*x+front.forward*front.footprint.min.y;
    const auto b=back.centre+along*(x+(key%3 ? .28f : -.21f))+back.forward*back.footprint.min.y;
    canvas(m,{a.x,front.base+3.685f,a.y},{b.x,back.base+3.61f,b.y},{along.x,0,along.y},width,key,lod);
}

} // namespace gen::parcel::alley
