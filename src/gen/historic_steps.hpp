#pragma once

#include "gen/placement.hpp"

namespace gen::stone::historic {

// The structural slab stays solid. Shallow iron ventilation grilles below
// the windows do not introduce door openings or extra interior storeys.
inline void cellar(MeshBuilder& m,const OfficeParams& p,float bottom,int lod) {
    if (bottom>-.281f || lod>=2) return;
    const auto& s=p.facade;
    const auto& b=p.box;
    const auto front=footprintWalls(b.min,b.max,0)[0];
    const auto& f=front.frame;
    const auto bays=repeatAlong(front.width-2.f*s.corner,s.bay);
    const bool tall=p.stone==StoneHouse::Brownstone;
    const float top=-.073f,base=std::max(bottom+.043f,tall ? -.355f : -.205f);
    const float half=tall ? .404f : .322f;
    for (int i=0;i<bays.count;++i) {
        if (i==bays.count/2 || (!tall && i%2)) continue;
        const float x=s.corner+bays.centre(i),left=x-half,right=x+half;
        m.surface={Material::TrimPaint,{.034f,.037f,.04f}};
        m.face(f,{{left,base},{right,top}},.018f);
        if (lod) continue;
        m.surface={Material::Concrete,s.groundWall.tint*1.217f};
        m.block(f,{{left-.064f,top},{right+.064f,top+.051f}},0,.088f);
        for (const float side:{left-.048f,right})
            m.block(f,{{side,base},{side+.048f,top}},0,.055f,kFront|kLeft|kRight);
        m.surface={Material::Aluminum,{.238f,.223f,.204f}};
        for (int j=1;j<=7;++j) {
            const float a=left+half*.25f*j;
            m.face(f,{{a-.014f,base},{a+.014f,top}},.035f);
        }
        m.face(f,{{left,.5f*(top+base)-.009f},{right,.5f*(top+base)+.009f}},.047f);
    }
}

inline void rail(MeshBuilder& m,const Placement& p,int lod) {
    constexpr Surface iron{Material::Aluminum,{.105f,.124f,.138f}};
    constexpr Surface brass{Material::Aluminum,{.794f,.544f,.271f}};
    const auto& steps=p.entry;
    const auto run=glm::vec3(0,-steps.rise,.3f);
    const auto length=float(steps.count-1)*run;
    for (const float side:{-1.f,1.f}) {
        const auto first=steps.start+glm::vec3(side*.711f,p.base,.094f);
        for (int i=0;i<steps.count;++i) {
            const auto base=first+float(i)*run;
            const bool end=i==0 || i==steps.count-1;
            const float radius=end ? .034f : .019f;
            m.surface=iron;
            m.box(base+glm::vec3(0,.419f,0),{radius,end ? .474f : .426f,radius},kNoBottom);
            if (lod) continue;
            if (end) {
                m.box(base+glm::vec3(0,.052f,0),{.054f,.055f,.054f},kNoBottom);
                m.surface=brass;
                m.box(base+glm::vec3(0,.895f,0),{.048f,.031f,.048f});
                m.box(base+glm::vec3(0,.936f,0),{.031f,.018f,.031f},kNoBottom);
            } else {
                m.surface=brass;
                m.box(base+glm::vec3(0,.468f,0),{.032f,.037f,.032f});
            }
        }
        const auto bar=[&](float h,float half) {
            const auto a=first+glm::vec3(-half,h,0)-run*.16f;
            m.beam(a,a+length+run*.32f,{2.f*half,0,0},{0,1.66f*half,0});
        };
        m.surface=iron;
        bar(.807f,.031f);
        if (!lod) bar(.184f,.017f);
    }
}

} // namespace gen::stone::historic
