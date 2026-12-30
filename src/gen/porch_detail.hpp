#pragma once

#include "gen/building.hpp"

#include <algorithm>

namespace gen::porch {

constexpr Surface plaster{Material::TrimPaint,{.93f,.92f,.88f}};
constexpr Surface iron{Material::Aluminum,{.089f,.106f,.118f}};
constexpr Surface limestone{Material::Concrete,{.76f,.724f,.63f}};

inline Surface accent(const VillaParams& p) {
    if (p.pitch==0) return iron;
    if (p.grand) return {Material::TrimPaint,{.159f,.25f,.235f}};
    return {Material::TrimPaint,glm::mix(p.facade.doorSpec.frameSurface.tint,iron.tint,.24f)};
}

// Garage windows are fixed lights in a solid door. They must not acquire
// a room or a pane id when the front facade's glass becomes transparent.
inline void garage(MeshBuilder& m,const Frame& f,float width,float rise,const VillaParams& p,int lod) {
    if (lod>=2) return;
    const auto type=rng::hash(p.seed,0x6A43);
    const bool linear=p.pitch==0 || (!p.grand && type%4==0);
    const bool split=width>5.85f && type%3==1;
    const int bays=p.grand ? 3 : split ? 2 : 1;
    const float bay=width/float(bays);
    const float dw=bay-(bays>1 ? .41f : bay>5.f ? 1.f : .8f);
    const Surface edge=linear ? iron : plaster;
    const Surface door{Material::TrimPaint,linear ? glm::vec3(.385f,.238f,.134f)
        : type%3==0 ? glm::mix(plaster.tint,accent(p).tint,.71f) : plaster.tint*.907f};
    const int n=std::clamp(int(dw/.679f+.5f),3,7);
    for (int i=0;i<bays;++i) {
        const float x=(.5f+i)*bay,l=x-dw*.5f,r=x+dw*.5f;
        m.surface=door;
        m.block(f,{{l,0},{r,2.2f}},0,.043f);
        m.surface=edge;
        if (lod) {
            m.face(f,{{l-.101f,2.205f},{r+.101f,2.332f}},.052f);
        } else {
            for (float j:{l-.059f,r+.059f})
                m.block(f,{{j-.06f,0},{j+.06f,2.207f}},0,.116f,kFront|kLeft|kRight);
            m.block(f,{{l-.132f,2.207f},{r+.132f,2.337f}},0,.139f);
            m.surface=iron;
            m.face(f,{{l,.016f},{r,.071f}},.051f);
            for (int k=1;k<(linear ? 10 : 4);++k) {
                const float y=(linear ? .218f : .55f)*k;
                m.face(f,{{l+.014f,y-.012f},{r-.014f,y+.005f}},.051f);
            }
        }
        const float pitch=(dw-.16f)/n;
        for (int j=0;j<n;++j) {
            const float a=l+.112f+pitch*j,b=a+pitch-.064f;
            if (!linear || j<(dw>4.f ? 3 : 1)) {
                if (!lod) {
                    m.surface=iron;
                    m.face(f,{{a,1.716f},{b,2.137f}},.059f);
                }
                m.surface={Material::TrimPaint,{.138f,.209f,.245f}};
                m.face(f,{{a+.029f,1.746f},{b-.029f,2.106f}},.067f);
                if (!lod) {
                    m.surface.tint*=1.686f;
                    m.face(f,{{a+.029f,1.994f},{b-.029f,2.106f}},.073f);
                    if (p.grand) {
                        m.surface=edge;
                        m.face(f,{{(a+b)*.5f-.015f,1.746f},{(a+b)*.5f+.015f,2.106f}},.081f);
                    }
                }
            }
            if (lod || linear) continue;
            for (int k=0;k<3;++k) {
                const float y=.55f*k;
                m.surface={door.material,door.tint*.58f};
                m.face(f,{{a,y+.107f},{b,y+.487f}},.054f);
                m.surface.tint=door.tint*1.058f;
                m.face(f,{{a+.031f,y+.141f},{b-.031f,y+.467f}},.06f);
            }
        }
        if (lod) continue;
        m.surface=iron;
        m.block(f,{{x-.134f,.846f},{x+.134f,.893f}},.059f,.123f,kAllFaces);
        for (float end:{-.112f,.112f})
            m.block(f,{{x+end-.021f,.799f},{x+end+.021f,.949f}},.031f,.094f);
    }
    if (lod || rise<.474f) return;
    const float c=width*.5f;
    m.surface=iron;
    m.face(f,{{c-.451f,2.522f},{c+.451f,2.762f}},.012f);
    m.surface=edge;
    for (int j=0;j<4;++j) {
        const float y=2.544f+.062f*j;
        m.block(f,{{c-.474f,y},{c+.474f,y+.027f}},.008f,.063f,kFront|kBottom);
    }
}

inline void chimney(MeshBuilder& m,glm::vec3 top,float base,float depth,int lod) {
    const auto brick=m.surface;
    const float h=top.y-base;
    if (lod>=2) {
        m.box(top-glm::vec3{0,h*.5f,0},{.45f,h*.5f,depth},kNoBottom);
        return;
    }
    // Fit the crown and two terracotta flues inside the original height.
    m.box(top-glm::vec3{0,.5f*(h+.353f),0},{.45f,.5f*(h-.353f),depth},kNoBottom&~kTop);
    if (!lod) {
        m.surface.tint*=.69f;
        m.box(top-glm::vec3{0,.474f,0},{.493f,.065f,depth+.043f});
    }
    m.surface=limestone;
    m.box(top-glm::vec3{0,.298f,0},{.549f,.069f,depth+.085f});
    for (float x:{-.222f,.222f}) {
        m.surface=brick;
        m.box(top+glm::vec3{x,-.119f,0},{.142f,.119f,.142f},kNoBottom);
        if (lod) continue;
        m.box(top+glm::vec3{x,-.044f,0},{.17f,.033f,.17f});
        m.surface=iron;
        m.quad(top+glm::vec3{x,.005f,0},{.109f,0,0},{0,0,-.109f});
    }
}

inline void entrance(MeshBuilder& m,const Frame& f,const FacadeSpec& s,float floor,int lod) {
    if (lod || !s.door) return;
    const float w=.5f*s.doorSpec.width;
    const Surface trim=s.a.trimSurface;
    const float top=s.doorSpec.sill+s.doorSpec.height;
    for (float side:{-1.f,1.f}) {
        const float x=side*(w+.049f);
        m.surface=trim;
        m.block(f,{{x-.046f,floor},{x+.046f,top}},0,.091f,kFront|kLeft|kRight);
        m.block(f,{{x-.057f,floor},{x+.057f,floor+.239f}},0,.124f,kFront|kLeft|kRight|kTop);
        m.block(f,{{x-.057f,top-.124f},{x+.057f,top}},0,.121f,kFront|kLeft|kRight|kBottom);
    }
    // Pair the porch light on the left with a brass bell on the right.
    m.surface=iron;
    m.block(f,{{w+.135f,1.193f},{w+.213f,1.361f}},0,.049f);
    m.surface={Material::Aluminum,{.82f,.594f,.256f}};
    m.block(f,{{w+.153f,1.267f},{w+.195f,1.313f}},.048f,.066f);
    m.surface={Material::Cloth,{.317f,.201f,.103f}};
    m.quad(f.at(0,floor+.008f,.481f),f.right*.474f,-f.out*.245f);
    m.surface.tint*=.43f;
    for (float z:{.265f,.697f})
        m.quad(f.at(0,floor+.013f,z),f.right*.457f,-f.out*.013f);
}

// Colonnades on large verandas have a stone footing and paired mouldings.
// Keep all low elements inside the solid post and clear of the walkway.
inline void post(MeshBuilder& m,const VillaParams& p,float x,float y,float z,float base,int lod) {
    const float radius=y>3.f ? .17f : .12f;
    const Surface finish=p.pitch==0 ? iron : plaster;
    m.surface=finish;
    m.box({x,.5f*y,z},{radius,.5f*y,radius},kNoBottom&~kTop);
    m.surface=limestone;
    m.box({x,.23f,z},{base,.23f,base},kNoBottom);
    if (lod>=2) return;
    m.surface=finish;
    const float w=radius+.071f;
    m.box({x,y-.084f,z},{w,.084f,w},kAllFaces&~kTop);
    if (lod) return;
    m.surface=accent(p);
    m.box({x,.445f,z},{base+.017f,.045f,base+.017f});
    m.box({x,y-.168f,z},{w+.006f,.034f,w+.006f});
    if (y>3.f) {
        m.surface.tint=glm::mix(finish.tint,m.surface.tint,.231f);
        for (float dx:{-.086f,0.f,.086f})
            m.quad({x+dx,.5f*y+.131f,z+radius+.006f},{.021f,0,0},{0,.5f*y-.413f,0});
        return;
    }
    if (p.grand || p.pitch==0) return;
    m.surface=finish;
    m.beam({x-.060f,y-.618f,z-.067f},{x-.060f,y-.027f,z-.763f},
           {.12f,0,0},{0,.102f,.087f});
}

inline void eaves(MeshBuilder& m,const VillaParams& p,float x,float z,float w,float y,float depth,int lod) {
    if (lod>=2) return;
    m.surface=accent(p);
    m.box({x,y+.025f,z+depth},{w+.041f,.057f,.049f},kNoBack);
    if (lod) return;
    // The soffit is offset from the old slab underside, with exposed
    // rafter tails on the street edge on pitched-roof houses.
    m.surface={Material::FloorBoards,{.93f,.741f,.532f}};
    m.quad({x,y-.009f,z+depth*.5f},{w-.03f,0,0},{0,0,depth*.487f});
    m.surface=p.pitch==0 ? iron : plaster;
    if (p.pitch>0.f) {
        const int n=std::max(3,int(w*1.949f));
        for (int i=0;i<n;++i) {
            const float dx=(float(i)+.5f)*2*w/n-w;
            m.box({x+dx,y-.067f,z+depth-.192f},{.073f,.062f,.241f},kAllFaces&~kTop);
        }
    }
    if (w<4.f || p.pitch==0 || p.facade.floors<2 || p.grand) return;
    const float span=w*.29f+.19f;
    m.surface=p.roof;
    m.gableRoof({x-span,z+.468f},{x+span,z+depth+.067f},y+.251f,.668f,false,.103f,&plaster);
    m.surface=accent(p);
    m.box({x,y+.264f,z+depth+.071f},{span+.091f,.059f,.037f});
    for (float side:{-1.f,1.f})
        m.beam({x+side*(span+.09f),y+.235f,z+depth+.058f},
               {x,y+.907f,z+depth+.058f},{0,.071f,0},{0,0,.077f});
}

// Keep the carved truss in the space between the attic arch and the
// front ridge. On a low gable that space is too short to fit a king post.
inline void verge(MeshBuilder& m,const Wall& front,float top,float run,float rise,
                  Surface trim,Surface colour,int lod) {
    if (lod || run<1.f || rise<1.f) return;
    const auto& f=front.frame;
    const float x=front.width*.5f;
    const float span=std::min(run*.373f,1.58f);
    const float y=top+rise*(1.f-span/run)-.018f;
    if (y<top+2.271f) return;
    m.surface=trim;
    m.block(f,{{x-span,y-.117f},{x+span,y+.016f}},0,.117f);
    m.block(f,{{x-.071f,y-.255f},{x+.071f,top+rise-.084f}},.032f,.163f);
    m.surface=colour;
    m.block(f,{{x-.105f,y-.237f},{x+.105f,y-.155f}},.019f,.191f);
    for (float end:{-1.f,1.f}) {
        m.beam(f.at(x+end*.056f,y+.014f,.014f),
               f.at(x+end*span*.556f,y+(top+rise-y)*.393f,.014f),
               f.up*.089f,f.out*.069f);
        m.block(f,{{x+end*span*.78f-.049f,y-.18f},{x+end*span*.78f+.049f,y+.04f}},.107f,.14f);
    }
}

inline void veranda(MeshBuilder& m,const Frame& f,float x0,float x1,float d,float h,
                    float roof,Surface colour) {
    m.surface={Material::FloorBoards,{.91f,.704f,.491f}};
    m.quad(f.at((x0+x1)*.5f,h+.004f,d*.5f),f.right*((x1-x0)*.495f),-f.out*(d*.493f));
    m.surface=colour;
    m.block(f,{{x0-.158f,roof-.047f},{x1+.158f,roof+.017f}},d+.241f,d+.329f);
    const int n=std::max(3,int((x1-x0)/.266f));
    for (int i=0;i<n;++i) {
        const float u=glm::mix(x0,x1,(i+.5f)/n);
        m.block(f,{{u-.064f,roof-.157f},{u+.064f,roof-.022f}},d-.047f,d+.229f,kNoBack&~kTop);
    }
}

} // namespace gen::porch
