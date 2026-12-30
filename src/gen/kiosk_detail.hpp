#pragma once

#include "gen/pump_detail.hpp"

namespace gen::fuelling {

constexpr Surface tea{Material::TrimPaint,{.019f,.208f,.153f}};
constexpr Surface cream{Material::TrimPaint,{.983f,.912f,.731f}};

inline void chiller(MeshBuilder& m,const Frame& f,int lod) {
    // The solid refrigerator case against the back wall is shared with
    // collision. Shelves, products and doors sit on its aisle-facing side.
    constexpr float z=-20.946f;
    m.surface=tea;
    m.block(f,{{-7.893f,2.184f},{-5.176f,2.637f}},-21.588f,z+.038f,kNoBack);
    m.surface=lit;
    lettering::text(m,f,-6.531f,2.408f,z+.054f,"DRINKS",.253f,false);
    if (lod) return;
    constexpr Surface pack[]{green,amber,ivory,{Material::TrimPaint,{.672f,.085f,.039f}},
                             {Material::TrimPaint,{.055f,.186f,.495f}}};
    for (int door=0;door<3;++door) {
        const float u=-7.862f+door*.89f;
        m.surface={Material::TrimPaint,{.17f,.237f,.257f}};
        m.face(f,{{u,.236f},{u+.842f,2.139f}},z);
        for (int j=0;j<4;++j) {
            const float y=.266f+j*.473f;
            m.surface=zinc;
            m.block(f,{{u,y},{u+.841f,y+.048f}},z,z+.119f,kFront|kTop);
            for (int i=0;i<5;++i) {
                const float x=u+.111f+i*.155f;
                m.surface=pack[(door*3+j+i/3)%5];
                m.block(f,{{x-.057f,y+.048f},{x+.057f,y+.331f}},z,z+.078f,kFront|kLeft|kRight);
                m.surface=ivory;
                m.face(f,{{x-.031f,y+.331f},{x+.031f,y+.383f}},z+.063f);
                m.face(f,{{x-.057f,y+.147f},{x+.057f,y+.211f}},z+.093f);
            }
        }
        m.surface=lit;
        m.face(f,{{u+.009f,.276f},{u+.03f,2.09f}},z+.147f);
        m.surface=iron;
        m.block(f,{{u+.779f,.91f},{u+.84f,1.418f}},z+.098f,z+.208f,kNoBack);
    }
}

inline void snacks(MeshBuilder& m,const Frame& f,Surface stripe) {
    const Frame shelf{f.at(-8.193f,0,-18.407f),-f.out,f.up,f.right};
    constexpr Surface red{Material::TrimPaint,{.803f,.113f,.059f}};
    const Surface packs[]{red,tea,stripe,amber,cream};
    for (int row=0;row<4;++row) {
        const float y=.468f+.41f*row;
        for (int i=0;i<20;++i) {
            const float x=.225f*(i-9.5f);
            const float top=y+((row+i/4)%2 ? .239f : .289f);
            m.surface=packs[(row+i/4)%5];
            m.block(shelf,{{x-.091f,y},{x+.091f,top}},-.112f,.092f,kFront|kLeft|kRight|kTop);
            m.surface=(row+i/4)%5==4 ? red : cream;
            m.face(shelf,{{x-.091f,y+.114f},{x+.091f,y+.161f}},.103f);
            if (i%4) continue;
            m.surface=amber;
            m.face(shelf,{{x-.063f,y-.062f},{x+.078f,y-.012f}},.177f);
        }
    }
}

inline void counter(MeshBuilder& m,const Frame& f,int lod) {
    const Frame till{f.at(-2.8f,0,-20.92f)};
    // Keep the outside shop name separate from the food counter.
    m.surface=lit;
    lettering::text(m,till,0,2.52f,-.062f,"SANDWICHES",.409f,false);
    if (lod) return;
    const Frame sign{till.at(0,0,6.281f),till.right*1.391f,till.up,till.out};
    lettering::text(m,sign,0,2.771f,0,"Odd",.481f,false);
    m.surface=amber;
    for (float end:{-1.f,1.f}) {
        m.face(till,{{end*1.121f-.327f,2.742f},{end*1.121f+.327f,2.803f}},6.277f);
        m.surface=cream;
        m.block(till,{{end*1.083f-.044f,.198f},{end*1.083f+.044f,.716f}},.401f,.446f,kNoBack);
        m.surface=amber;
    }
    m.surface=cream;
    m.face(till,{{-.895f,.263f},{.895f,.674f}},.419f);
    m.surface=tea;
    lettering::text(m,till,0,.473f,.429f,"Odd",.293f,false);
    // The hooded lintel light washes the serving area and the menu.
    m.surface=iron;
    m.block(till,{{-.677f,2.979f},{.677f,3.073f}},.944f,1.181f,kNoBack);
    for (float x:{-.549f,.549f})
        m.block(till,{{x-.016f,3.077f},{x+.016f,3.833f}},1.047f,1.081f,kFront|kLeft|kRight);
    m.surface=lit;
    m.quad(till.at(0,2.966f,1.061f),till.right*.595f,till.out*.087f);
    m.surface=iron;
    m.block(till,{{-1.534f,1.264f},{-.599f,1.919f}},-.609f,-.367f,kNoBack);
    m.surface=cream;
    for (int i=0;i<4;++i) {
        const float y=1.376f+i*.117f;
        m.face(till,{{-1.481f,y},{-1.074f+.061f*i,y+.031f}},-.351f);
        m.face(till,{{-.801f,y},{-.687f,y+.031f}},-.351f);
    }
}

inline void kioskTrim(MeshBuilder& m,const Frame& f,Surface stripe,int lod) {
    // Separate the shop and stair door from the display glass. Both
    // openings stay clear up to their original masonry lintels.
    m.surface=iron;
    for (float x:{-8.411f,-4.264f,-1.386f,3.068f,6.772f})
        m.block(f,{{x-.047f,.488f},{x+.047f,2.867f}},-15.112f,-14.921f,kNoBack);
    for (const auto run:{glm::vec2(-8.489f,-4.162f),glm::vec2(-1.425f,6.819f)}) {
        m.surface=zinc;
        m.block(f,{{run.x,.429f},{run.y,.528f}},-15.102f,-14.866f,kNoBack);
        m.surface=stripe;
        m.face(f,{{run.x,.117f},{run.y,.232f}},-15.049f);
    }
    m.surface=iron;
    m.block(f,{{6.937f,2.474f},{8.53f,2.957f}},-15.109f,-14.886f,kNoBack);
    m.surface=lit;
    lettering::text(m,f,7.731f,2.716f,-14.865f,"STAIRS",.267f,false);
    if (lod) return;
    // Small promotional cards in the outer bays.
    for (float x:{.469f,5.732f}) {
        m.surface=cream;
        m.block(f,{{x-.434f,.916f},{x+.434f,2.432f}},-14.988f,-14.951f,kNoBack);
        m.surface=tea;
        m.face(f,{{x-.389f,1.363f},{x+.389f,2.391f}},-14.936f);
        mark(m,f,x,1.811f,-14.915f,.364f);
        m.surface=iron;
        lettering::text(m,f,x,1.153f,-14.909f,"Odd",.231f,false);
    }
}

inline void finish(MeshBuilder& m,const Placement& p,int lod) {
    if (lod>=2) return;
    const Frame f{pumpOrigin(p)};
    const auto stripe=brand(p);
    mast(m,f,p.seed,lod);
    canopy(m,f,lod);
    for (int i=0;i<3;++i) for (int j=0;j<2;++j)
        dispenser(m,{f.at((i-1)*5.6f,0,-7.95f+(j ? -1.39f : 1.39f))},i*2+j,lod);
    kioskTrim(m,f,stripe,lod);
    counter(m,f,lod);
    chiller(m,f,lod);
    if (!lod) snacks(m,f,stripe);
}

} // namespace gen::fuelling
