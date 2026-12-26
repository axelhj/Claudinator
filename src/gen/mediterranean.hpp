#pragma once

#include "gen/building.hpp"
#include <array>

namespace gen {

inline void mediterraneanFinish(BuildingParams& b,Footprint lot,Rng& r,bool avenue) {
    constexpr std::array<glm::vec3,8> plaster{{
        {.97f,.74f,.34f},{.93f,.58f,.18f},{.98f,.84f,.53f},{.98f,.93f,.81f},
        {.91f,.65f,.29f},{.84f,.42f,.25f},{.89f,.81f,.66f},{.97f,.89f,.72f}}};
    const Surface render{Material::TrimPaint,r.pick(plaster)};
    if (b.type==BuildingType::Villa) {
        auto& house=b.villa;
        house.facade.wall=house.facade.groundWall=render;
        if (house.pitch>0.f) {
            house.hip=true;
            house.pitch=r.uniform(.24f,.36f);
            house.roof={Material::Shingles,{.83f,.35f,.2f}};
        }
        return;
    }
    if (b.type!=BuildingType::Loft) return;
    auto& p=b.office;
    p.box=lot.inset(.12f);
    p.waterTank=false;
    p.hvac=0;
    p.parapet=r.uniform(.55f,.96f);
    auto& f=p.facade;
    f.floors=avenue ? r.range(5,7) : (r.chance(.82f) ? 4 : 3);
    f.groundHeight=3.75f;
    f.floorHeight=r.uniform(3.04f,3.32f);
    f.wall=render;
    f.groundWall={Material::Concrete,{.97f,.88f,.72f}};
    f.bay=avenue ? r.uniform(3.6f,4.35f) : r.uniform(3.05f,3.64f);
    f.corner=.46f;
    f.frenchBalconies=true;
    f.topOwn=false;
    f.a=defaultWindow(WindowKind::Casement);
    f.a.glass=Glass::Home;
    f.a.width=r.uniform(1.17f,1.43f);
    f.a.height=2.34f;
    f.a.sill=.19f;
    f.a.cols=2;
    f.a.rows=3;
    f.a.lintel=true;
    f.a.shutters=r.chance(avenue ? .24f : .76f);
    constexpr std::array<glm::vec3,4> paint{{{.1f,.31f,.24f},{.12f,.29f,.42f},{.37f,.18f,.12f},{.2f,.34f,.3f}}};
    f.a.shutterTint=r.pick(paint);
    f.a.frameSurface={Material::TrimPaint,{.96f,.9f,.77f}};
    f.b=f.a;
    if (!p.shops) {
        f.ground=defaultWindow(WindowKind::Arched);
        f.ground.sill=.66f;
        f.ground.height=2.55f;
        f.ground.width=1.65f;
    }
}

inline void mediterraneanRoof(MeshBuilder& m,const OfficeParams& p,float h,int lod) {
    const auto c=p.box.centre();
    if (p.seed%3==0) {
        m.surface={Material::Shingles,{1.72f,.55f,.29f}};
        const auto roof=p.box.inset(.22f);
        m.hipRoof(roof.min,roof.max,h+p.parapet+(lod<2 ? .08f : 0.f),std::min(2.4f,p.box.size().x*.16f),.2f);
        return;
    }
    if (p.seed%3==1) return;
    m.surface={Material::TrimPaint,{.37f,.21f,.12f}};
    for (float x : {-2.3f,2.3f}) for (float z : {-1.55f,1.55f})
        m.box({c.x+x,h+1.24f,c.y+z},{.085f,1.24f,.085f},kNoBottom);
    for (float z : {-1.55f,1.55f}) m.box({c.x,h+2.56f,c.y+z},{2.54f,.08f,.1f});
    m.surface={Material::Cloth,{.96f,.79f,.55f}};
    m.box({c.x,h+2.67f,c.y},{2.53f,.035f,1.8f});
    if (lod<2) {
        m.surface={Material::Cloth,{.74f,.25f,.16f}};
        for (int i=-4;i<=4;i+=2)
            m.box({c.x+i*.56f,h+2.72f,c.y},{.28f,.015f,1.8f});
    }
}

// Shallow Juliet guards sit outside the actual casement opening. Keep the
// rail and sill at middle distance, reducing the ironwork to a silhouette.
inline void juliet(MeshBuilder& m,const Frame& f,Rect pane,std::uint64_t seed,int lod) {
    const float l=pane.min.x-.13f,r=pane.max.x+.13f,y=pane.min.y;
    m.surface={Material::Concrete,{1.f,.94f,.82f}};
    if (lod) {
        m.face(f,{{l-.055f,y-.14f},{r+.055f,y}},.33f);
        m.surface={Material::Aluminum,{.092f,.099f,.1f}};
        for (float h : {.1f,.91f}) m.face(f,{{l,y+h},{r,y+h+.09f}},.28f);
        for (float x : {l,r}) m.face(f,{{x-.04f,y},{x+.04f,y+.94f}},.28f);
        return;
    }
    m.block(f,{{l-.055f,y-.14f},{r+.055f,y}},0,.36f);
    m.surface={Material::Aluminum,{.092f,.099f,.1f}};
    m.block(f,{{l-.035f,y+.94f},{r+.035f,y+1.f}},.24f,.31f);
    m.block(f,{{l,y+.1f},{r,y+.14f}},.25f,.295f);
    for (float x : {l,r}) {
        m.block(f,{{x-.026f,y},{x+.026f,y+.94f}},.25f,.30f);
        m.block(f,{{x-.026f,y+.94f},{x+.026f,y+1.f}},0,.24f);
    }
    for (int i=1;i<12;++i) {
        const float x=glm::mix(l,r,float(i)/12.f);
        m.face(f,{{x-.014f,y+.14f},{x+.014f,y+.94f}},.277f);
    }
    m.block(f,{{l,y+.74f},{r,y+.77f}},.26f,.29f);
    if (seed%4) return;
    const float c=pane.centre().x;
    m.surface={Material::TrimPaint,{.69f,.28f,.14f}};
    m.block(f,{{c-.46f,y+.61f},{c+.46f,y+.83f}},.30f,.55f);
    m.surface={Material::TrimPaint,{.16f,.46f,.13f}};
    m.block(f,{{c-.42f,y+.83f},{c+.42f,y+.95f}},.31f,.54f);
    m.surface={Material::Cloth,seed%8 ? glm::vec3(.89f,.09f,.36f) : glm::vec3(.99f,.4f,.13f)};
    for (int i=-2;i<=2;++i) {
        const float x=c+i*.17f,h=y+.91f+.058f*(i%2);
        m.block(f,{{x-.063f,h-.064f},{x+.063f,h+.064f}},.5f,.61f);
    }
}

} // namespace gen
