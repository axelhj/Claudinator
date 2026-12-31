#pragma once

#include "gen/placement.hpp"
#include "gen/exterior_detail.hpp"
#include "gen/service_letters.hpp"

#include <algorithm>
#include <string>

namespace gen::row {

// Eaves, roof pitch and masonry bond run continuously along a terrace.
// Paint, front door, letterbox and interiors belong to the individual home.
inline RowDetails details(std::uint64_t seed) {
    const auto key=rng::hash(seed,0xF057);
    const int height=int(key%100);
    return {std::uint8_t(key/100%8),std::uint8_t(height<18 ? 1 : height<72 ? 2 : height<98 ? 3 : 4),
            std::uint8_t(1+key/800%78)};
}

inline OfficeParams house(std::uint64_t seed,Footprint box,int front,std::uint8_t party,RowHouse tenure,RowDetails row) {
    OfficeParams p;
    p.front=front;
    p.box=box;
    p.seed=seed;
    p.partyWalls=party;
    p.rowHouse=tenure;
    p.row=row;
    p.hvac=0;
    p.canopy=false;
    p.parapet=0;
    auto& f=p.facade;
    f.seed=seed;
    f.floors=row.floors;
    f.groundHeight=3.24f;
    f.floorHeight=2.94f;
    f.corner=.38f;
    const auto width=front%2 ? box.size().y : box.size().x;
    f.bay=std::max(1.9f,(width-2.f*f.corner)/3.f);
    f.door=true;
    f.doorSpec=defaultDoor();
    f.doorSpec.width=1.27f;
    Rng r(rng::hash(seed,0xAB11));
    constexpr glm::vec3 doors[]={{.13f,.24f,.27f},{.32f,.048f,.025f},{.055f,.14f,.22f},{.12f,.25f,.19f},
                                 {.75f,.36f,.052f},{.43f,.125f,.074f},{.21f,.31f,.42f}};
    constexpr glm::vec3 render[]={{.96f,.79f,.54f},{.54f,.73f,.78f},{.64f,.75f,.55f},{.9f,.55f,.39f},
                                  {.91f,.86f,.75f},{.52f,.59f,.69f}};
    constexpr glm::vec3 brick[]={{.83f,.48f,.32f},{.78f,.51f,.42f},{.67f,.42f,.34f},{.89f,.72f,.55f}};
    const bool owned=tenure==RowHouse::Owned;
    const auto accent=owned ? r.pick(doors) : doors[row.style%4];
    f.doorSpec.frameSurface={Material::TrimPaint,accent};
    f.doorSpec.trimSurface={Material::TrimPaint,{.93f,.89f,.78f}};
    f.wall=row.style<4 ? Surface{Material::Brick,brick[row.style]*r.uniform(.92f,1.08f)}
                       : Surface{row.style==7 ? Material::Clapboard : Material::TrimPaint,r.pick(render)};
    f.groundWall=row.style==6 ? Surface{Material::Brick,brick[0]} : f.wall;
    f.a=defaultWindow(row.style%2 ? WindowKind::Sash : WindowKind::Casement);
    f.a.width=1.64f;
    f.a.sill=.79f;
    f.a.height=1.68f;
    f.a.lintel=f.a.sillTrim=true;
    f.a.rows=row.style%2 ? 3 : 2;
    f.a.cols=2;
    f.a.frameSurface={Material::TrimPaint,{.92f,.9f,.83f}};
    f.a.shutters=false;
    f.windowGardens=owned;
    f.groundOwn=true;
    f.ground=f.b=f.a;
    f.ground.width=std::min(1.98f,f.bay-.6f);
    f.ground.height=1.85f;
    return p;
}

inline BuildingParams model(const Placement& placement) {
    BuildingParams b;
    b.type=BuildingType::RowHouse;
    b.office=house(placement.seed,placement.lot,0,placement.partyWalls,placement.rowHouse,placement.row);
    return b;
}

inline OfficeParams standalone(std::uint64_t seed,Footprint lot,int front) {
    const auto size=lot.size();
    const float width=std::min(8.7f,front%2 ? size.y : size.x);
    const float depth=std::min(13.5f,(front%2 ? size.x : size.y)-1.4f);
    const auto box=frontBox(lot,front,width,depth,1.35f);
    return house(seed,box,front,0,seed%2 ? RowHouse::Owned : RowHouse::Rented,details(seed));
}

inline void draw(MeshBuilder& m,const OfficeParams& p,int lod) {
    const auto start=m.size();
    const auto& f=p.facade;
    const float h=facadeHeight(f);
    const auto walls=footprintWalls(p.box.min,p.box.max,0);
    for (int face=0;face<4;++face) {
        const auto& wall=walls[face];
        if (p.partyWalls&(1<<face)) {
            m.surface=f.wall;
            m.face(wall.frame,{{0,0},{wall.width,h}});
        } else buildFacade(m,wall,f,(face-p.front+4)%4,lod);
    }
    const auto& front=walls[p.front];
    const auto& gate=front.frame;
    const float w=front.width,d=walls[(p.front+1)%4].width;
    const auto rise=d*(p.row.style%2 ? .16f : .114f);
    const Surface tile{Material::Shingles,p.row.style%3 ? glm::vec3(.39f,.42f,.48f) : glm::vec3(.87f,.38f,.25f)};
    const Surface ivory{Material::TrimPaint,{.87f,.848f,.781f}};
    for (int i=0;i<4;++i) {
        const auto& side=walls[(i+p.front)%4].frame;
        if (i%2) {
            m.surface=f.wall;
            m.tri(side.at(0,h),side.at(d,h),side.at(d*.5f,h+rise),{0,h},{d,h},{d*.5f,h+rise});
        } else {
            m.surface=tile;
            m.quad(side.at(0,h),side.at(w,h),side.at(w,h+rise,-d*.5f),side.at(0,h+rise,-d*.5f),
                   {0,0},{w,0},{w,.5f*d},{0,.5f*d});
            if (lod<2) {
                m.surface=ivory;
                m.block(side,{{0,h-.19f},{w,h+.01f}},-.02f,.16f,kAllFaces);
            }
        }
    }
    if (lod>=2) return;
    const Surface metal{Material::Aluminum,{.131f,.169f,.196f}};
    const auto ridge=h+rise;
    m.surface=tile;
    m.block(gate,{{0,ridge-.051f},{w,ridge+.08f}},-.5f*d-.13f,-.5f*d+.13f,kAllFaces);
    m.surface={Material::Brick,{.72f,.48f,.345f}};
    m.block(gate,{{.14f,ridge-.56f},{.74f,ridge+.81f}},-.5f*d-.55f,-.5f*d+.35f,kAllFaces);
    m.surface=ivory;
    m.block(gate,{{.064f,ridge+.81f},{.816f,ridge+.925f}},-.5f*d-.627f,-.5f*d+.422f,kAllFaces);
    const auto door=entrance(front,f);
    const float x=door.centre().x;
    const float canopy=p.rowHouse==RowHouse::Owned ? 1.03f : .62f;
    m.surface=metal;
    m.block(gate,{{x-1.024f,2.626f},{x+1.024f,2.734f}},0,canopy,kAllFaces);
    for (int i=0;i<f.floors-1;++i) {
        const float y=f.groundHeight+i*f.floorHeight;
        m.surface=ivory;
        m.block(gate,{{0,y-.095f},{w,y+.04f}},0,.09f);
    }
    if (lod) return;
    m.surface={Material::Brick,{.86f,.396f,.226f}};
    for (float z:{-.336f,.137f}) m.cylinder(gate.at(.44f,ridge+.925f,-d*.5f+z),.132f,.31f,8,true);
    m.surface=metal;
    for (auto i:{0,2}) {
        const auto& side=walls[(i+p.front)%4].frame;
        m.block(side,{{0,h-.152f},{w,h+.017f}},.15f,.264f,kAllFaces);
        m.block(side,{{.05f,.138f},{.17f,h-.137f}},.04f,.169f,kAllFaces);
    }
    const auto box=door.max.x+.38f;
    const auto accent=f.doorSpec.frameSurface;
    m.surface=accent;
    m.block(gate,{{box-.221f,.947f},{box+.221f,1.348f}},0,.139f);
    m.block(gate,{{box-.192f,1.487f},{box+.192f,1.708f}},0,.032f);
    m.surface=ivory;
    m.block(gate,{{box-.164f,1.224f},{box+.164f,1.269f}},.133f,.167f);
    lettering::text(m,gate,box,1.599f,.041f,std::to_string(p.row.number),.143f,false);
    for (auto sign:{-1.f,1.f}) {
        const float a=x+sign*.865f;
        m.surface=ivory;
        m.block(gate,{{a-.05f,2.356f},{a+.05f,2.626f}},0,.167f);
        m.block(gate,{{a-.05f,2.515f},{a+.05f,2.626f}},.166f,canopy*.76f);
    }
    porchLight(m,front,f,lod,start,true);
}

}
