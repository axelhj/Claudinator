#pragma once

#include "gen/boardwalk.hpp"
#include "seafront.hpp"

namespace gen::seawall {
using V=glm::vec3;
using P=glm::dvec2;
constexpr V up(0,1,0);
constexpr Surface limestone{Material::Concrete,{1.14f,1.05f,.90f}};
constexpr Surface coping{Material::Concrete,{1.54f,1.49f,1.29f}};
constexpr Surface metal{Material::Aluminum,{.18f,.24f,.27f}};

inline void guard(MeshBuilder& m,V a,V b,V in,int lod,bool collision) {
    m.surface=limestone;
    m.beam(a,b,in*.39f,up*(collision ? 1.03f : .45f));
    if (collision) return;
    m.surface=coping;
    m.beam(a+.45f*up-in*.033f,b+.45f*up-in*.033f,in*.456f,.095f*up);
    if (lod>1) return;
    m.surface=metal;
    for (float f:{0.f,.5f,1.f}) m.cylinder(glm::mix(a,b,f)+in*.19f+up*.54f,.044f,.45f,6);
    for (float h:{.72f,.96f}) m.beam(a+h*up+in*.145f,b+h*up+in*.145f,in*.09f,up*.065f);
}

// The end of the flight continues below the lowest possible sand level.
// Collision follows the continuous pitch, avoiding a lip at each tread.
inline void steps(MeshBuilder& m,V start,V along,V out,int lod,bool collision) {
    const auto left=start-1.95f*along,right=start+1.95f*along;
    constexpr int n=33;
    const auto run=.316f*out-.18f*up;
    m.surface=limestone;
    if (collision || lod>1) m.beam(left,right,float(n)*run,-.4f*up);
    else for (int i=0;i<n;++i) {
        const auto tread=float(i)*run;
        m.beam(left+tread,right+tread,.316f*out,-.20f*up);
    }
    for (const float sign:{1.f,-1.f}) {
        const auto a=start+sign*1.95f*along,b=a+float(n)*run;
        const auto width=along*(sign*.22f);
        m.surface=limestone;
        m.beam(a+.24f*up,b+.24f*up,width,-6.2f*up);
        if (!collision && lod<2) {
            m.surface=metal;
            for (int i=0;i<n;i+=5) m.cylinder(a+.5f*width+float(i)*run,.044f,1.02f,7);
            m.beam(a+.98f*up+.33f*width,b+.98f*up+.33f*width,.33f*width,.07f*up);
        }
    }
}

inline bool palm(unsigned j,unsigned count) {
    return j>=2 && j+1<count && j%2==0 && std::abs(int(j)-int(count/2))>1;
}

inline void front(MeshBuilder& m,V a,V b,V u,V v,unsigned j,unsigned count,int lod,bool collision) {
    const auto in=glm::normalize(u-a),along=glm::normalize(b-a);
    if (j==4 || j+4==count) {
        const V c=.5f*(a+b);
        guard(m,a,c-1.95f*along,in,lod,collision);
        guard(m,c+1.95f*along,b,in,lod,collision);
        steps(m,c,along,-in,lod,collision);
    } else guard(m,a,b,in,lod,collision);
    if (j==1) guard(m,a,u,along,lod,collision);
    if (j+1==count) guard(m,b,v,-along,lod,collision);
    if (palm(j,count)) {
        const V p=u-in*2.35f;
        m.surface=limestone;
        m.cylinder(p,1.02f,.39f,10);
        if (!collision) {
            m.surface=coping;
            m.cylinder(p+.39f*up,1.08f,.095f,10);
            m.surface={Material::TrimPaint,{.21f,.14f,.08f}};
            m.cylinder(p+.485f*up,.88f,.016f,10);
        }
    }
}

inline void trees(std::vector<Plant>& plants,const town::Waterfront& walk,grid::CellCoord cell) {
    for (unsigned j=1;j<walk.ring.size();++j) {
        if (!palm(j,unsigned(walk.ring.size()))) continue;
        const P p=walk.ring[j-1].edge(walk.width-2.35);
        if (grid::cellAt(p.x,p.y)!=cell) continue;
        const auto d=p-grid::cellOrigin(cell);
        Rng r(rng::hash(0xBEA4,int(p.x),int(p.y)));
        plants.push_back({Model(int(Model::PalmA)+r.below(3)),{float(d.x),walk.height+.4f,float(d.y)},
                          r.uniform(0.f,6.28f),r.uniform(.82f,1.15f),{.97f,1.f,.88f}});
    }
}
}
