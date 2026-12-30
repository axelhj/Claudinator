#pragma once

#include "mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

// Loose stone sits on the same pair of triangles as the formation. Sample
// the diagonal explicitly: bilinear positions float on a twisting bank.
inline void ballastStones(MeshBuilder& m,Rng& r,glm::vec3 a,glm::vec3 b,glm::vec3 c,glm::vec3 d,bool toe) {
    if (glm::distance(a,d)<.65f || glm::distance(b,c)<.65f || glm::distance(a,b)<3.f) return;
    const auto along=glm::normalize(b-a);
    const auto count=toe ? 8 : 5;
    for (int j=0;j<count;++j) {
        const float u=(j+r.uniform(.27f,.73f))/count;
        const float v=r.uniform(.09f,toe ? .37f : .89f);
        const auto p=u>v ? a*(1-u)+b*(u-v)+c*v : a*(1-v)+c*u+d*(v-u);
        auto n=u>v ? glm::cross(b-a,c-a) : glm::cross(c-a,d-a);
        if (std::abs(n.y)<.001f) continue;
        n=glm::normalize(n)*(n.y>0 ? 1.f : -1.f);
        const auto lateral=glm::normalize(glm::cross(n,along));
        const auto axis=glm::cross(lateral,n);
        const float radius=r.uniform(.074f,toe ? .247f : .164f);
        const auto base=p-n*(radius*.21f);
        const auto x=axis*radius,z=lateral*(radius*r.uniform(.58f,1.04f));
        const glm::vec3 rim[]{base+x+z*.13f,base+z-x*.28f,base-x-z*.18f,base-z+x*.17f};
        const auto peak=p+n*(radius*r.uniform(.31f,.71f))+x*r.uniform(-.28f,.28f);
        m.surface={Material::Rock,glm::vec3(.62f,.548f,.45f)*r.uniform(.57f,1.22f)};
        for (int k=0;k<4;++k)
            m.tri(rim[k],rim[(k+1)%4],peak,{0,0},{radius*1.35f,0},{radius*.52f,radius});
    }
}

// Add the bearing seat at the end of the slab. The wall is already sealed
// by the foundation. The cap follows the actual bank outline on each side,
// including asymmetric shoulders on bends and narrowed retaining walls.
struct Wing {
    glm::vec3 joint,shoulder,toe;
};

inline void abutmentDetail(MeshBuilder& m,const Wing& left,const Wing& right,
                           glm::vec3 face,int lod,bool drains) {
    if (lod>=2) return;
    const auto d=right.joint-left.joint;
    const float width=glm::length(glm::vec2(d.x,d.z));
    if (width<3.6f) return;
    const auto centre=(right.joint+left.joint)*.5f;
    const auto across=d/width;
    const glm::vec3 up(0,1,0);
    const auto at=[&](float x,float h,float z) { return centre+across*x+up*h+face*z; };
    const Surface stone{Material::Concrete,{.81f,.795f,.755f}};
    const Surface iron{Material::Aluminum,{.28f,.295f,.30f}};
    const Surface rubber{Material::Rubber,{.123f,.127f,.128f}};
    const float half=width*.5f;
    m.surface=stone;
    m.beam(at(-half-.14f,-.41f,-.13f),at(half+.14f,-.41f,-.13f),up*.32f,face*.55f);
    const int pads=std::clamp(int(width/3.f+.5f),2,8);
    m.surface=rubber;
    for (int i=0;i<pads;++i) {
        const float x=width*((i+.5f)/pads-.5f);
        m.beam(at(x-.39f,-.11f,-.04f),at(x+.39f,-.11f,-.04f),up*.125f,face*.40f);
    }
    for (const Wing& wing:{left,right}) {
        if (glm::distance(wing.toe,wing.shoulder)<1.9f) continue;
        m.surface=stone;
        const auto start=wing.shoulder-up*.125f-face*.12f;
        const auto end=wing.toe-up*.125f-face*.12f;
        m.beam(start,end,up*.215f,face*.285f);
    }
    if (lod>0) return;
    // The thin steel fillet casts a continuous shadow under the sill.
    m.surface=iron;
    m.beam(at(-half-.09f,-.463f,.26f),at(half+.09f,-.463f,.26f),up*.06f,face*.115f);
    if (!drains) return;
    const float height=std::min({left.joint.y-left.toe.y,right.joint.y-right.toe.y,7.f});
    if (height<1.38f) return;
    const auto ink=[&](Surface s,float x,float y,float z,float w,float h) {
        m.surface=s;
        const float sign=glm::dot(glm::cross(across,up),face)>0.f ? 1.f : -1.f;
        m.quad(at(x,y,z),across*(w*sign*.5f),up*(h*.5f));
    };
    const Surface seam{Material::Concrete,{.53f,.52f,.49f}};
    const Surface stain{Material::Concrete,{.64f,.625f,.58f}};
    for (int i=0;i<pads;++i) {
        const float x=width*((i+.5f)/pads-.5f);
        if (i) ink(seam,x-width/(2*pads),-.5f*(height+.42f),.012f,.026f,height-.42f);
        const float y=-std::min(height*.66f,1.58f);
        ink(stain,x,.5f*(y-height),.013f,.18f,height+y);
        ink(stone,x,y,.022f,.26f,.19f);
        ink(rubber,x,y,.031f,.186f,.122f);
    }
}

}
