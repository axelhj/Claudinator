#pragma once
#include "gen/shopfront.hpp"
#include "plots.hpp"

namespace gen {
// Shops step down the slope individually and leave a wide centre opening
// on both sides for the paths out to the surrounding street network.
template<class Height>
void boutiques(MeshBuilder& m,const town::Plot& p,glm::vec2 half,int lod,Height height) {
    constexpr glm::vec3 plasters[]={{.81f,.75f,.63f},{.83f,.80f,.71f},{.71f,.64f,.54f},{.62f,.70f,.68f}};
    const Surface frame{Material::Aluminum,{.12f,.135f,.14f}},glass{Material::Glass,{.27f,.43f,.48f}};
    const int count=std::max(2,int((half.x-8)/9.6f));
    const float width=(half.x-8)/count,depth=std::min(6.f,half.y-7.5f);
    if(depth<2.f) return;
    for(float side:{-1.f,1.f}) for(float dir:{-1.f,1.f}) for(int i=0;i<count;++i) {
        const auto seed=rng::hash(p.seed,i,int(side),int(dir));
        const float x=dir*(6+(i+.5f)*width),z=side*(half.y-depth-1);
        const float y=height(x,z);
        const bool upper=seed%4!=0;
        const float h=upper?7.88f:4.85f;
        const auto box=[&](Surface finish,float u,float up,float out,float w,float v,float d) {
            m.surface=finish;
            m.windowId=finish.material==Material::Glass?0x58000000u:0;
            m.box({x+u,y+up,z-side*out},{w,v,d});
            m.windowId=0;
        };
        box({Material::Concrete,plasters[(seed>>8)%4]},0,h*.5f-.85f,-depth*.5f,width*.5f-.02f,h*.5f+.85f,depth*.5f);
        box(frame,0,h,-depth*.5f,width*.5f,.14f,depth*.5f+.18f);
        box(glass,0,1.58f,.035f,width*.44f,1.38f,.04f);
        if(upper) for(int j:{-1,0,1}) {
            const float u=j*width*.295f;
            box(glass,u,6.12f,.045f,.8f,1.04f,.05f);
            if(!lod) box(frame,u,5.02f,.11f,.91f,.07f,.19f);
        }
        if(lod>=2) continue;
        for(int j:{-3,-1,1,3}) box(frame,j*width*.122f,1.58f,.08f,.055f,1.56f,.052f);
        box(frame,0,2.52f,.09f,width*.122f,.06f,.055f);
        FacadeSpec spec;
        spec.groundHeight=4.53f;
        spec.bay=3.55f;
        spec.frenchBalconies=p.seed%3==1;
        const float front=z-side*.105f;
        const auto walls=footprintWalls({x-.5f*width,front-std::max(0.f,-side)},
                                        {x+.5f*width,front+std::max(0.f,side)},y);
        shopfront(m,walls[side<0?0:2],spec,seed,lod);
    }
}
}
