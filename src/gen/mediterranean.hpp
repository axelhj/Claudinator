#pragma once

#include "gen/house_finish.hpp"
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

inline void juliet(MeshBuilder& m,const Frame& f,Rect pane,std::uint64_t house,std::uint64_t seed,int lod) {
    const float l=pane.min.x-.13f,r=pane.max.x+.13f,y=pane.min.y;
    const auto style=rng::hash(house,0xF04D)%3;
    const Surface iron{Material::Aluminum,style==1 ? glm::vec3(.079f,.135f,.117f) : glm::vec3(.079f,.083f,.09f)};
    m.surface={Material::Concrete,{1.f,.94f,.82f}};
    if (lod) {
        m.face(f,{{l-.055f,y-.14f},{r+.055f,y}},.33f);
        m.surface=iron;
        for (float h : {.1f,.91f}) m.face(f,{{l,y+h},{r,y+h+.09f}},.28f);
        for (float x : {l,r}) m.face(f,{{x-.04f,y},{x+.04f,y+.94f}},.28f);
        return;
    }
    m.block(f,{{l-.055f,y-.14f},{r+.055f,y}},0,.36f);
    m.surface=iron;
    m.block(f,{{l-.035f,y+.94f},{r+.035f,y+1.f}},.24f,.31f,kAllFaces);
    m.block(f,{{l,y+.1f},{r,y+.14f}},.25f,.295f,kFront|kTop|kBottom|kBack);
    for (float x : {l,r}) {
        m.block(f,{{x-.026f,y},{x+.026f,y+.94f}},.25f,.30f,kFront|kLeft|kRight|kBack);
        m.block(f,{{x-.026f,y+.94f},{x+.026f,y+1.f}},0,.24f,kTop|kLeft|kRight|kBottom);
    }
    if (style==2) {
        // Four lozenges between the two rails. The frame follows the house,
        // while occupancy of each individual window box follows the room.
        constexpr int count=4;
        const float span=(r-l)/count;
        for (int i=0;i<count;++i) {
            const float x=l+(i+.5f)*span;
            for (float v : {-.2f,.2f}) for (float sign : {-1.f,1.f})
                m.quad(f.at(x+sign*.25f*span,y+.54f+v,.273f),f.right*.016f,
                       f.up*.2f-f.right*(v*sign*1.25f*span));
        }
    } else {
        const int count=style==1 ? 9 : 12;
        for (int i=1;i<count;++i) {
            const float x=glm::mix(l,r,float(i)/float(count));
            m.face(f,{{x-.014f,y+.14f},{x+.014f,y+.94f}},.277f);
        }
        m.block(f,{{l,y+.74f},{r,y+.77f}},.26f,.29f,kFront|kTop|kBottom|kBack);
    }
    if (seed%4) return;
    const float x=pane.centre().x;
    Rng plants(seed);
    m.surface={Material::TrimPaint,plants.chance(.73f) ? glm::vec3(.65f,.267f,.14f) : glm::vec3(.24f,.425f,.49f)};
    m.block(f,{{x-.44f,y+.617f},{x+.44f,y+.806f}},.283f,.53f,kAllFaces);
    m.surface.tint*=1.21f;
    m.block(f,{{x-.46f,y+.786f},{x+.46f,y+.836f}},.274f,.549f);
    auto bed=f;
    bed.origin+=.128f*f.out;
    windowFlowers(m,bed,x,y+.842f,.82f,plants);
}

} // namespace gen
