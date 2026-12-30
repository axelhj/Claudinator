#pragma once

#include "gen/desert_house.hpp"

namespace gen::desert {

inline Surface dye(const VillaParams& p) {
    constexpr glm::vec3 pigment[]{{.733f,.214f,.122f},{.127f,.421f,.392f},{.828f,.434f,.118f},
                                  {.204f,.286f,.457f},{.486f,.119f,.072f},{.653f,.516f,.281f}};
    return {Material::Cloth,pigment[rng::hash(p.seed,0x3D6)%6]};
}

inline void wovenCanopy(MeshBuilder& m,const VillaParams& p,LocalBox b,int lod) {
    const auto c=(b.max+b.min)*.5f,r=(b.max-b.min)*.5f;
    const auto colour=dye(p);
    if (lod>=2) {
        m.surface={Material::Cloth,glm::mix(colour.tint,lime.tint,.38f)};
        m.box(c,r);
        return;
    }
    const float h=b.max.y;
    m.surface=timber;
    for (float x:{b.min.x+.16f,b.max.x-.16f})
        m.box({x,c.y,c.z},{.079f,r.y,r.z+.123f});
    for (float z:{b.min.z+.16f,b.max.z-.16f})
        m.box({c.x,h-.224f,z},{r.x+.138f,.08f,.085f});
    // Two edges of the canvas are tied to the side beams. Let it sag
    // slightly across its span. Each stripe follows the same curve.
    const int steps=lod ? 2 : 6, bands=lod ? 5 : 11;
    const float pitch=2*r.z/bands;
    const auto at=[&](int i,int j) {
        const float u=2.f*i/steps-1;
        return glm::vec3(c.x+u*r.x,h+.019f-.142f*(1-u*u),b.min.z+j*pitch);
    };
    for (int j=0;j<bands;++j) {
        m.surface=(j%3==1) ? Surface{Material::Cloth,lime.tint} : colour;
        for (int i=0;i<steps;++i) {
            const auto a=at(i,j),b0=at(i,j+1),c0=at(i+1,j+1),d=at(i+1,j);
            m.quad(a,b0,c0,d,{0,0},{0,pitch},{1,pitch},{1,0});
            m.quad(d,c0,b0,a,{1,0},{1,pitch},{0,pitch},{0,0});
        }
    }
    if (lod) return;
    for (float x:{b.min.x,b.max.x}) {
        m.surface=colour;
        m.box({x,h-.095f,c.z},{.011f,.114f,r.z},kAllFaces&~kTop);
        m.surface=lime;
        m.box({x,h-.158f,c.z},{.019f,.017f,r.z+.004f},kRight|kLeft);
    }
}

inline void cushionedSeat(MeshBuilder& m,const VillaParams& p,LocalBox b) {
    const auto c=(b.max+b.min)*.5f,r=(b.max-b.min)*.5f;
    const auto cloth=dye(p);
    m.surface=honey;
    m.box(c,r,kNoBottom);
    const int count=std::max(3,int(2*r.x/.721f));
    const float pitch=2*r.x/count;
    for (int i=0;i<count;++i) {
        const float x=b.min.x+(i+.5f)*pitch;
        m.surface=cloth;
        m.box({x,b.max.y+.073f,c.z},{pitch*.492f,.072f,r.z+.039f},kNoBottom);
        if (i%2) m.surface={Material::Cloth,{.921f,.78f,.563f}};
        m.box({x,b.max.y+.356f,b.min.z+.067f},{pitch*.482f,.219f,.116f},kNoBottom);
    }
    m.surface=cloth;
    const glm::vec3 rug(c.x,b.min.y+.014f,b.max.z+.937f);
    m.quad(rug,{r.x,0,0},{0,0,-.806f});
    m.surface={Material::Cloth,lime.tint};
    for (float end:{-1.f,1.f}) {
        for (float z:{.605f,.726f})
            m.quad(rug+glm::vec3(0,.01f,z*end),{r.x-.051f,0,0},{0,0,-.032f});
        m.quad(rug+glm::vec3((r.x-.081f)*end,.01f,0),{.032f,0,0},{0,0,-.543f});
    }
    for (int i=-1;i<=1;++i) {
        const auto centre=rug+glm::vec3(.541f*r.x*i,.01f,0);
        m.surface={Material::Cloth,{.96f,.647f,.225f}};
        m.quad(centre,{.188f,0,.191f},{.188f,0,-.191f});
        m.surface=cloth;
        m.quad(centre+glm::vec3(0,.008f,0),{.107f,0,.109f},{.107f,0,-.109f});
    }
}

inline void terrace(MeshBuilder& m,const VillaParams& p,int lod) {
    const auto& b=p.box;
    const auto c=b.centre(),r=.5f*b.size();
    const float y=facadeHeight(p.facade);
    constexpr Surface floors[]{
        {Material::FloorTile,{.852f,.552f,.347f}}, {Material::FloorTile,{.949f,.772f,.554f}},
        {Material::Concrete,{1.037f,.96f,.834f}}, {Material::Paving,{1.154f,.998f,.765f}},
        {Material::FloorTile,{.871f,.706f,.525f}}, {Material::Concrete,{1.049f,.938f,.772f}}};
    m.surface=floors[rng::hash(p.seed,0x6C28)%6];
    m.quad({c.x,y+(lod>=2 ? parapet : 0),c.y},{r.x,0,0},{0,0,-r.y});
    const auto walls=footprintWalls(b.min,b.max,y);
    for (int i=0;i<4;++i) {
        const auto& [f,w]=walls[i];
        m.surface=lime;
        if (lod>=2) {
            m.face(f,{{0,0},{w,parapet}});
            continue;
        }
        // Side runs abut the front and back runs. There is only one
        // upward-facing coping stone at a corner.
        const float end=i%2 ? .30f : 0;
        m.block(f,{{end,0},{w-end,parapet}},-.30f,0,
                i%2 ? kFront|kBack : kFront|kBack|kRight|kLeft);
        const float trim=i%2 ? end : -.077f;
        m.surface=honey;
        m.block(f,{{trim,parapet},{w-trim,parapet+.088f}},-.30f,.077f,
                i%2 ? kFront|kBack|kTop : kNoBottom);
        if (lod || i%2==0 || w<4.2f) continue;
        // Project the scuppers beyond the whitewash on the side walls.
        for (float x:{1.266f,w-1.266f}) {
            m.surface=honey;
            m.block(f,{{x-.164f,-.062f},{x+.164f,.143f}},0,.462f,kNoBack);
            m.surface=recess;
            m.face(f,{{x-.108f,-.007f},{x+.108f,.102f}},.471f);
        }
    }
    terraceParts(p,[&](Terrace kind,LocalBox box) {
        switch (kind) {
            case Terrace::Post: {
                m.surface=timber;
                const auto centre=(box.max+box.min)*.5f;
                m.box(centre,(box.max-box.min)*.5f,kFront|kBack|kRight|kLeft);
                if (lod) return;
                m.surface=honey;
                m.box({centre.x,y+.137f,centre.z},{.137f,.137f,.137f},kNoBottom);
                m.surface=ochre;
                m.box({centre.x,box.max.y-.174f,centre.z},{.104f,.069f,.104f});
                return;
            }
            case Terrace::Canopy: return wovenCanopy(m,p,box,lod);
            case Terrace::Seat:
                if (!lod) cushionedSeat(m,p,box);
                return;
        }
    });
}

} // namespace gen::desert
