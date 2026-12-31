#pragma once

#include "abandoned.hpp"
#include "gen/service_letters.hpp"
#include "mesh.hpp"
#include "rng.hpp"

namespace gen::derelict {

using Field=town::abandoned::Field;
constexpr float depth=float(Field::halfDepth),width=float(Field::halfWidth);
constexpr float eave=float(Field::eaves),rise=4.2f,door=17.f,lintel=8.5f;
constexpr float hatch=-11.2f,hatchHalf=1.12f,hatchTop=2.65f;
constexpr Surface wood{Material::TrimPaint,{.38f,.25f,.144f}};
constexpr Surface cream{Material::TrimPaint,{.817f,.743f,.582f}};
constexpr Surface red{Material::TrimPaint,{.548f,.192f,.116f}};
constexpr Surface dark{Material::TrimPaint,{.199f,.153f,.117f}};
constexpr Surface rust{Material::StandingSeam,{.407f,.241f,.141f}};

inline Frame endFace(float s) {
    return {{s*depth,0,0},{0,0,-s},{0,1,0},{s,0,0}};
}

inline void plankWall(MeshBuilder& m,const Frame& f,Rect r,int lod,Rng& rng,float offset=0.f) {
    m.surface=red;
    m.block(f,r,offset-.29f,offset,kAllFaces);
    if (lod>=2) return;
    const auto boards=repeatAlong(r.w(),lod==1 ? .97f : .284f);
    for (int i=0;i<boards.count;++i) {
        const float x=r.min.x+boards.step*i;
        const auto shade=glm::mix(red.tint,wood.tint,rng.uniform(.02f,.51f))*rng.uniform(.74f,1.22f);
        m.surface={Material::TrimPaint,shade};
        m.face(f,{{x,r.min.y},{x+boards.step-.018f,r.max.y}},offset+.014f);
        if (lod) continue;
        m.surface={Material::TrimPaint,shade*.6f};
        m.face(f,{{x+boards.step-.018f,r.min.y},{x+boards.step,r.max.y}},offset+.017f);
        if (rng.chance(.42f)) {
            // Chipped lower ends expose greyed grain where rain hits the sill.
            const float edge=r.min.y+rng.uniform(.071f,.85f);
            m.surface={Material::TrimPaint,wood.tint*rng.uniform(.75f,1.2f)};
            m.tri(f.at(x,r.min.y,offset+.029f),f.at(x+.19f,r.min.y,offset+.029f),
                  f.at(x+.05f,edge,offset+.029f),{0,0},{.19f,0},{.05f,edge});
        }
    }
}

inline void wings(MeshBuilder& m,int lod,Rng& rng) {
    for (float s:{-1.f,1.f}) {
        const Frame f{{0,0,s*width},{s,0,0},{0,1,0},{0,0,s}};
        constexpr float sill=5.56f,head=7.65f;
        plankWall(m,f,{{-depth,0},{depth,sill}},lod,rng);
        plankWall(m,f,{{-depth,head},{depth,eave}},lod,rng);
        m.surface={Material::Glass,{.192f,.286f,.324f}};
        m.block(f,{{-depth,sill},{depth,head}},-.156f,-.12f,kFront|kBack);
        m.surface=cream;
        for (float y:{.16f,sill,head,eave-.15f})
            m.block(f,{{-depth,y-.123f},{depth,y+.123f}},-.36f,.102f,kAllFaces);
        for (int i=0;i<=6;++i) {
            const float x=i*5.f-depth;
            m.surface=cream;
            m.block(f,{{x-.124f,.02f},{x+.124f,eave-.015f}},-.44f,.14f,kAllFaces);
            if (i==6 || lod>=2) continue;
            for (int j=1;j<5;++j) {
                const float at=x+j;
                m.block(f,{{at-.044f,sill},{at+.044f,head}},-.21f,-.051f,kAllFaces);
            }
            const float y=(head+sill)*.5f;
            m.block(f,{{x,y-.043f},{x+5.f,y+.043f}},-.242f,-.032f,kAllFaces);
            if (lod || !rng.chance(.33f)) continue;
            m.surface=wood;
            for (float h:{.08f,.378f,1.51f})
                m.beam(f.at(x+.471f,sill+h,.138f),f.at(x+4.f,sill+h+.21f,.134f),
                       f.up*.225f,f.out*.047f);
        }
    }
}

inline void maintenanceExit(MeshBuilder& m,int lod,Rng& rng) {
    const auto f=endFace(-1.f);
    plankWall(m,f,{{-width,0},{hatch-hatchHalf,eave}},lod,rng);
    plankWall(m,f,{{hatch+hatchHalf,0},{width,eave}},lod,rng);
    plankWall(m,f,{{hatch-hatchHalf,hatchTop},{hatch+hatchHalf,eave}},lod,rng);
    m.surface=cream;
    m.block(f,{{hatch-hatchHalf-.23f,hatchTop},{hatch+hatchHalf+.23f,hatchTop+.23f}},-.39f,.154f,kAllFaces);
    for (float s:{-1.f,1.f}) {
        const float edge=hatch+s*(hatchHalf+.11f);
        m.block(f,{{edge-.11f,0},{edge+.11f,hatchTop}},-.36f,.128f,kAllFaces);
        m.block(f,{{s*width-.163f,0},{s*width+.163f,eave}},-.31f,.148f,kAllFaces);
    }
    if (lod>=2) return;
    // The personnel door is folded all the way back along the rear wall.
    const float x=hatch+hatchHalf+.27f;
    m.surface=dark;
    m.block(f,{{x,0},{x+2.18f,hatchTop}},.09f,.211f,kAllFaces);
    m.surface=wood;
    m.face(f,{{x+.1f,.1f},{x+2.08f,hatchTop-.1f}},.224f);
    m.surface=rust;
    m.block(f,{{x+1.79f,1.12f},{x+2.f,1.175f}},.216f,.329f);
}

inline void rearTrusses(MeshBuilder& m,int lod,Rng& rng) {
    if (lod>=2) return;
    const Frame f{{-depth+.29f,0,0},{0,0,-1},{0,1,0},{1,0,0}};
    constexpr float left=-hatch-hatchHalf,right=-hatch+hatchHalf;
    // Keep the walk-through opening below the tie beam clear. Unpainted
    // battens and replacement planks are visible behind the tailplane.
    const float post[]{-17.8f,-12.f,-6.f,0.f,6.f,left-.11f,right+.11f,17.8f};
    for (int k=1;k<8;++k) {
        const float l=post[k-1],r=post[k],sill=k==6 ? hatchTop : 0.f;
        if (!lod) {
            const auto boards=repeatAlong(r-l,.358f);
            for (int i=0;i<boards.count;++i) {
                const auto x=l+i*boards.step;
                m.surface={Material::TrimPaint,glm::mix(wood.tint,red.tint,rng.uniform(.08f,.63f))*
                                      rng.uniform(.72f,1.22f)};
                m.face(f,{{x,sill},{x+boards.step-.018f,eave-.02f}},.023f);
            }
        }
        m.surface=wood;
        if (k!=6) for (float y:{.16f,3.98f,7.93f})
            m.block(f,{{l,y-.115f},{r,y+.115f}},.026f,.113f,kAllFaces);
        m.surface=dark;
        if (k!=6) {
            const float a=k%2==0 ? l : r,b=k%2==0 ? r : l;
            m.beam(f.at(a,4.05f,.114f),f.at(b,7.83f,.114f),f.up*.24f,f.out*.067f);
        }
        m.block(f,{{r-.105f,0},{r+.105f,eave}},.036f,.19f,kAllFaces);
    }
    m.surface=cream;
    m.block(f,{{-3.98f,5.33f},{3.98f,6.83f}},.199f,.266f,kAllFaces);
    m.surface=red;
    lettering::text(m,f,0,6.08f,.29f,"NO SMOKING",.88f,false);
    m.surface={Material::TrimPaint,{.182f,.317f,.255f}};
    m.block(f,{{left+.13f,2.96f},{right-.13f,3.76f}},.047f,.154f,kAllFaces);
    m.surface=cream;
    lettering::text(m,f,-hatch,3.36f,.187f,"EXIT",.512f,false);
}

inline void slidingLeaves(MeshBuilder& m,int lod,Rng& rng) {
    const auto f=endFace(1.f);
    m.surface=dark;
    m.block(f,{{-24.f,lintel},{24.f,eave}},-.32f,.92f,kAllFaces);
    m.surface=rust;
    m.block(f,{{-24.2f,eave-.148f},{24.2f,eave+.13f}},.92f,1.16f,kAllFaces);
    for (float s:{-1.f,1.f}) {
        m.surface=cream;
        m.block(f,{{s*17.5f-.5f,0},{s*17.5f+.5f,eave}},-.36f,.04f,kAllFaces);
        // Three telescoping leaves per side, left open under a rusted rail.
        for (int i=lod>=2 ? 2 : 0;i<=2;++i) {
            const float x=s*(19.9f+.25f*(2-i)),d=.36f+i*.39f;
            plankWall(m,f,{{x-2.86f,.112f},{x+2.86f,lintel-.08f}},lod,rng,d);
            m.surface=cream;
            for (float edge:{-2.745f,2.745f})
                m.block(f,{{x+edge-.115f,.079f},{x+edge+.115f,lintel-.023f}},d-.34f,d+.079f,kAllFaces);
            for (float y:{.2f,4.27f,8.29f})
                m.block(f,{{x-2.641f,y-.113f},{x+2.641f,y+.113f}},d-.311f,d+.069f,kAllFaces);
            if (i<2) continue;
            for (float y:{.29f,4.381f}) for (float turn:{-1.f,1.f})
                m.beam(f.at(x-2.645f*turn,y,d+.045f),f.at(x+2.645f*turn,y+3.606f,d+.045f),
                       f.up*.205f,f.out*(turn<0.f ? .051f : .087f));
            m.surface=dark;
            m.block(f,{{x-s*2.39f-.087f,1.f},{x-s*2.39f+.087f,2.34f}},d+.044f,d+.22f);
        }
    }
}

inline void gables(MeshBuilder& m,int lod) {
    for (float s:{-1.f,1.f}) {
        const auto f=endFace(s);
        m.surface=red;
        m.tri(f.at(-width,eave),f.at(width,eave),f.at(0,eave+rise),{-width,0},{width,0},{0,rise});
        m.surface=wood;
        m.tri(f.at(width,eave,-.08f),f.at(-width,eave,-.08f),f.at(0,eave+rise,-.08f),
              {width,0},{-width,0},{0,rise});
        m.surface=cream;
        for (float side:{-1.f,1.f}) {
            m.beam(f.at(side*18.62f,eave-.253f,.07f),f.at(0,eave+rise-.119f,.07f),
                   f.up*.272f,f.out*.225f);
            if (lod>=2) continue;
            for (float x:{3.55f,7.44f,11.31f}) {
                const auto y=eave+rise*(1.f-x/width);
                m.block(f,{{side*x-.097f,eave},{side*x+.097f,y}},.012f,.114f,kAllFaces);
            }
            m.beam(f.at(side*3.55f,eave+.12f,.023f),f.at(side*9.9f,eave+1.768f,.023f),
                   f.up*.198f,f.out*.136f);
        }
        if (s>0.f && lod<2) {
            m.surface=dark;
            m.block(f,{{-2.05f,eave+.5f},{2.05f,eave+3.14f}},.035f,.138f);
            m.surface=cream;
            lettering::text(m,f,0,eave+1.825f,.162f,"07",1.935f,false);
        }
    }
}

inline void cover(MeshBuilder& m,int lod,Rng& rng) {
    // Unequally weathered sheet iron. Leave its underside and wooden
    // king-post trusses visible through the open doors.
    for (float s:{-1.f,1.f}) {
        const auto pitch=glm::vec3(0,-rise,s*width)*(18.91f/width);
        const int sheets=lod<2 ? 16 : 1;
        const float span=31.6f/sheets;
        for (int i=0;i<sheets;++i) {
            const glm::vec3 ridge{-15.8f+i*span,eave+rise,0};
            m.surface={Material::CorrugatedSteel,glm::mix(glm::vec3(.357f,.374f,.359f),rust.tint,
                       lod>=2 ? .4f : rng.chance(.21f) ? .91f : rng.uniform(.0f,.43f))};
            m.beam(ridge,ridge+pitch,{span,0,0},{0,.157f,0});
        }
        m.surface=cream;
        m.box({0,eave-.316f,s*18.85f},{15.85f,.163f,.098f});
    }
    m.surface=rust;
    m.box({0,eave+rise+.152f,0},{15.86f,.137f,.491f});
    if (lod>=2) return;
    for (int i=0;i<=6;++i) {
        const float x=i*4.855f-14.565f;
        m.surface=wood;
        m.box({x,eave-.126f,0},{.175f,.138f,width});
        m.box({x,eave+rise*.5f,0},{.132f,rise*.5f,.133f});
        for (float s:{-1.f,1.f}) {
            m.beam({x-.116f,eave-.24f,s*width},{x-.116f,eave+rise-.24f,0},
                   {.232f,0,0},{0,.256f,0});
            m.beam({x-.086f,eave,0},{x-.086f,eave+rise*.426f,s*width*.5f},
                   {.172f,0,0},{0,.18f,0});
            if (!lod) m.box({x,4.35f,s*(width-.44f)},{.171f,4.35f,.131f});
        }
        if (!lod) {
            m.surface=dark;
            m.box({x,eave-.291f,0},{.172f,.188f,.362f});
        }
    }
}

inline void hangar(MeshBuilder& m,int lod,std::uint64_t seed) {
    Rng rng(seed);
    wings(m,lod,rng);
    maintenanceExit(m,lod,rng);
    slidingLeaves(m,lod,rng);
    gables(m,lod);
    cover(m,lod,rng);
    rearTrusses(m,lod,rng);
}

} // namespace gen::derelict
