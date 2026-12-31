#pragma once

#include "gen/placement.hpp"
#include "gen/entry_light.hpp"
#include "gen/service_letters.hpp"
#include "gen/building.hpp"

#include <algorithm>

namespace gen::apartments {

inline BuildingParams model(const Placement& placement) {
    auto building=randomBuilding(BuildingType::Loft,placement.seed,placement.lot,0);
    auto& p=building.office;
    p.apartments=true;
    p.shops=false;
    p.box=placement.lot.inset(.12f);
    p.waterTank=false;
    p.parapet=1.05f;
    p.hvac=1;
    auto& f=p.facade;
    const auto kind=rng::hash(p.seed,0xF147)%6;
    f.floors=placement.apartments;
    f.floorHeight=kind>=4 ? 3.14f : 3.02f;
    f.groundHeight=3.54f;
    f.corner=.62f;
    f.street=placement.street;
    // An odd number of bays puts the entrance on the hall centreline.
    const auto span=p.box.size().x-2*f.corner;
    const auto pairCount=std::max(1,int(span/(kind%2 ? 6.72f : 5.84f)));
    f.bay=span/(2*pairCount+1);
    f.detailFloors=4;
    f.groundOwn=f.topOwn=false;
    f.windowGardens=false;
    f.a=defaultWindow(kind==4 ? WindowKind::Sash : WindowKind::Casement);
    f.a.width=kind%2 ? 2.04f : 1.65f;
    f.a.height=kind%3 ? 1.82f : 2.22f;
    f.a.sill=kind%3 ? .63f : .23f;
    f.a.shutters=false;
    f.a.cols=kind%2 ? 3 : 2;
    f.a.rows=kind>=4 ? 2 : 1;
    f.a.frameSurface={Material::TrimPaint,kind%3 ? glm::vec3(.183f,.212f,.23f) : glm::vec3(.93f,.89f,.81f)};
    f.a.glass=Glass::Home;
    f.b=f.ground=f.top=f.a;
    f.frenchBalconies=false;
    f.door=true;
    f.doorSpec=defaultDoor();
    f.doorSpec.height=2.52f;
    f.doorSpec.width=1.51f;
    f.doorSpec.frameSurface={Material::TrimPaint,{.14f,.22f,.237f}};
    constexpr glm::vec3 plaster[]{
        {.89f,.858f,.775f},{.93f,.795f,.59f},{.743f,.789f,.802f},{.82f,.72f,.62f}
    };
    if (kind>=4) f.wall={Material::Brick,kind==5 ? glm::vec3(.69f,.338f,.203f) : glm::vec3(.61f,.48f,.407f)};
    else f.wall={Material::TrimPaint,plaster[rng::hash(p.seed,0xE01)%4]};
    f.groundWall={Material::Concrete,{.58f,.552f,.51f}};
    return building;
}

inline constexpr Surface charcoal{Material::TrimPaint,{.102f,.147f,.157f}};
inline constexpr Surface stone{Material::Concrete,{.89f,.88f,.814f}};
inline constexpr Surface pale{Material::TrimPaint,{.91f,.93f,.89f}};
inline constexpr Surface recess{Material::TrimPaint,{.216f,.203f,.167f}};

inline void dress(MeshBuilder& m,const OfficeParams& p,int lod) {
    if (lod>=2) return;
    const auto& s=p.facade;
    const auto walls=footprintWalls(p.box.min,p.box.max,0);
    const auto& [f,w]=walls[p.front];
    const auto bays=repeatAlong(w-2.f*s.corner,s.bay);
    const auto kind=rng::hash(p.seed,0xF147)%6;
    constexpr glm::vec3 colours[]{
        {.164f,.352f,.346f},{.58f,.246f,.137f},{.205f,.293f,.45f},{.779f,.52f,.186f},
        {.743f,.78f,.738f},{.307f,.384f,.254f},{.483f,.23f,.22f}
    };
    const Surface accent{Material::TrimPaint,colours[rng::hash(p.seed,0x441)%7]};
    const auto box=[&](Surface material,float l,float bottom,float r,float top,float a,float b) {
        m.surface=material;
        m.block(f,{{l,bottom},{r,top}},a,b,a>.02f ? kAllFaces : kNoBack);
    };
    const auto top=facadeHeight(s);
    for (int level=1;level<s.floors;++level) {
        const float y=s.groundHeight+(level-1)*s.floorHeight;
        for (int first=0;first<bays.count;) {
            const int count=std::min(bays.count-first,kind==0 ? bays.count : kind==4 ? 1 : 2);
            const int i=first;
            first+=count;
            if (kind==2 && (i/2+level)%3==0) continue;
            if (kind==4 && !(i%2)) continue;
            const auto code=rng::hash(p.seed,level,i,0xBA7);
            const float edge=kind==4 ? .365f : .126f;
            const float l=s.corner+i*bays.step+edge,r=s.corner+first*bays.step-edge;
            const float projection=kind==0 ? 1.3f : kind==4 ? .82f : 1.12f;
            if (r-l<.65f) continue;
            box(stone,l-.066f,y-.175f,r+.066f,y,-.012f,projection+.075f);
            const auto rail=kind==5 || kind==3 ? charcoal : accent;
            if (lod) {
                box(rail,l,y,r,y+.86f,projection-.08f,projection);
                continue;
            }
            box(rail,l,y+.09f,r,y+.80f,projection-.044f,projection);
            box(charcoal,l-.034f,y+.94f,r+.034f,y+.993f,projection-.068f,projection+.022f);
            const int n=std::max(2,int(std::ceil((r-l)/1.44f)));
            for (int j=0;j<=n;++j) {
                const float x=l+(r-l)*float(j)/n;
                box(kind<2 ? pale : charcoal,x-.022f,y,x+.022f,y+.94f,projection-.069f,projection+.013f);
            }
            for (float x:{l,r})
                box(rail,x-.027f,y,x+.027f,y+.912f,.014f,projection-.073f);
            if ((kind==1 || kind==3) && level+1<s.floors)
                box(kind==1 ? accent : stone,r-.155f,y,r-.052f,y+s.floorHeight-.176f,.022f,projection-.096f);
            if (level>4) continue;
            if (code%5==1) {
                box(recess,l+.23f,y+.695f,l+.91f,y+.958f,projection-.335f,projection-.092f);
                box({Material::TrimPaint,{.153f,.371f,.086f}},l+.156f,y+.96f,l+.983f,y+1.184f,
                    projection-.315f,projection-.072f);
                if (code&1) box({Material::TrimPaint,{.92f,.176f,.145f}},l+.24f,y+1.081f,l+.49f,y+1.235f,
                                 projection-.11f,projection-.048f);
            } else if (code%7==2) {
                const float x=.5f*(l+r);
                box({Material::Cloth,colours[(code/37)%7]},x-.348f,y+.46f,x+.348f,y+1.008f,
                    projection+.024f,projection+.044f);
                box(pale,x-.346f,y+.516f,x+.346f,y+.572f,projection+.042f,projection+.052f);
            }
        }
    }
    if (s.street!=StreetLevel::Housing) {
        constexpr std::string_view names[]={"GROCER","CAFE","PHARMACY","BOOKS","BAKERY","DELI"};
        for (const bool right:{false,true}) {
            if (!shopSide(s.street,right)) continue;
            const auto brand=rng::hash(p.seed,right,0x5107);
            const auto l=s.corner+(right ? (bays.count/2+1)*bays.step : 0.f);
            const auto r=l+(bays.count/2)*bays.step;
            const auto color=Surface{Material::TrimPaint,colours[brand%7]};
            box(color,l,2.786f,r,3.319f,-.044f,.19f);
            box(charcoal,l,2.701f,r,2.79f,-.017f,1.067f);
            box(color,l,2.542f,r,2.781f,1.057f,1.13f);
            if (lod) continue;
            m.surface=pale;
            lettering::text(m,f,(l+r)*.5f,3.056f,.204f,names[(brand/7)%6],.366f,false);
            for (float a=l+.16f;a<r-.15f;a+=.47f)
                box(pale,a-.097f,2.561f,a+.097f,2.778f,1.123f,1.146f);
        }
    }
    const float x=s.corner+bays.centre(bays.count/2);
    box(accent,x-1.42f,2.733f,x+1.42f,2.89f,-.015f,1.31f);
    box(stone,0,top-.12f,w,top+.036f,.012f,.28f);
    if (lod) return;
    m.windowId=kEntryLight;
    box({Material::Lamp,{1.14f,.90f,.63f}},x-.35f,2.692f,x+.35f,2.73f,.48f,.68f);
    m.windowId=0;
    box(charcoal,x-.999f,1.1f,x-.866f,1.6f,.027f,.091f);
    for (int i=0;i<5;++i)
        box(pale,x-.97f,1.16f+.081f*i,x-.887f,1.19f+.081f*i,.091f,.1f);
    for (int i=0;i<4;++i) {
        const float y=.87f+.183f*i;
        box(accent,x+.938f,y,x+1.322f,y+.162f,.012f,.146f);
        box(charcoal,x+.974f,y+.095f,x+1.271f,y+.119f,.146f,.158f);
    }
}
}
