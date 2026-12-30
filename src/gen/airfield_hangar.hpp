#pragma once

#include "gen/airfield.hpp"
#include "gen/airfield_entry.hpp"

namespace gen::airside {

inline void hangarSide(MeshBuilder& m,const Frame& f,float w,float y,
                       Surface walls,Surface mark,int lod) {
    using namespace terminal;
    // Real clerestories, glazed continuously inside the wall collider.
    // The thin glass sits between the jambs rather than over a solid wall.
    const float top=y-.98f, sill=top-2.229f;
    m.surface=walls;
    m.block(f,{{-w,0},{w,sill}},-.3f,0,kNoBottom);
    m.block(f,{{-w,top},{w,y}},-.3f,0,kAllFaces&~kTop);
    m.surface=lod>=2 ? Surface{Material::Glass,{.208f,.348f,.38f}} : glass;
    m.block(f,{{-w,sill},{w,top}},-.165f,-.135f,kFront|kBack);
    m.surface=mark;
    m.face(f,{{-w,sill-.631f},{w,sill-.123f}},.026f);
    if (lod>=2) return;
    const auto bays=repeatAlong(w*2,5.187f);
    m.surface=steel;
    for (float a:{sill,top})
        m.block(f,{{-w-.021f,a-.093f},{w+.021f,a+.093f}},-.346f,.124f,kAllFaces);
    m.surface=silver;
    for (int i=0;i<=bays.count;++i) {
        const float u=-w+i*bays.step;
        m.block(f,{{u-.104f,.019f},{u+.104f,y-.091f}},-.429f,.203f,kAllFaces);
        if (lod || i==bays.count) continue;
        for (int j=1;j<=2;++j) {
            const float p=u+bays.step*float(j)/3;
            m.block(f,{{p-.037f,sill+.04f},{p+.037f,top}},-.236f,-.058f,kFront|kBack|kLeft|kRight);
        }
    }
    if (lod) return;
    m.surface=concrete;
    m.block(f,{{-w,.019f},{w,.779f}},0,.14f,kFront|kTop);
    // Closed maintenance hatch on the field side of the service bay.
    const float x=-w+bays.step*.5f;
    m.surface=steel;
    m.block(f,{{x-.843f,0},{x+.843f,2.964f}},0,.174f);
    m.surface=walls;
    m.face(f,{{x-.716f,.074f},{x+.716f,2.839f}},.19f);
    m.surface={Material::Glass,{.089f,.209f,.291f}};
    m.face(f,{{x-.403f,1.497f},{x+.403f,2.551f}},.209f);
    m.surface=silver;
    m.block(f,{{x+.286f,1.181f},{x+.617f,1.238f}},.183f,.242f);
    m.surface=light;
    m.block(f,{{x-.641f,3.126f},{x+.641f,3.247f}},.004f,.169f);
}

inline void hangarDoor(MeshBuilder& m,const Frame& f,float w,float y,float rise,
                       bool military,bool mirror,int lod) {
    using namespace terminal;
    const float door=w-4.f, top=y-2.5f;
    const Surface mark=military ? orange : yellow;
    m.surface=military ? khaki : navy;
    m.block(f,{{-7.512f,top+.59f},{7.512f,y-.114f}},.01f,.238f);
    m.surface=light;
    lettering::text(m,f,0,y-1.054f,.28f,"HANGAR 01",1.349f,mirror);
    m.surface=mark;
    m.face(f,{{-w,y+.037f},{w,y+.327f}},.026f);
    if (lod>=2) return;
    m.surface=silver;
    m.block(f,{{-door-.491f,top},{door+.491f,top+.443f}},-.36f,.225f,kAllFaces);
    for (float side:{-1.f,1.f}) {
        m.surface=silver;
        const float edge=side*(door+.25f);
        m.block(f,{{edge-.25f,0},{edge+.25f,top}},-.331f,.201f,kAllFaces);
        m.beam(f.at(side*(w+.593f),y,.02f),f.at(0,y+rise,.02f),{0,-.249f,0},f.out*.192f);
        m.surface=steel;
        const float x=side*12.484f;
        m.block(f,{{x-4.726f,y-1.69f},{x+4.726f,y-.414f}},-.014f,.109f);
        if (!lod) {
            m.surface=silver;
            for (int j=0;j<5;++j) {
                const float v=y-1.532f+.221f*j;
                m.block(f,{{x-4.626f,v},{x+4.626f,v+.087f}},.105f,.177f,kFront|kBottom);
            }
            m.surface=mark;
            for (float v=.391f;v<top-.587f;v+=.858f)
                m.quad(f.at(edge,v,.226f),f.right*.222f-f.up*(side*.164f),f.up*.183f);
            const float right=side*(door+2.08f);
            m.surface=steel;
            m.block(f,{{right-.564f,1.077f},{right+.564f,2.8f}},0,.211f);
            m.surface=silver;
            m.face(f,{{right-.509f,1.138f},{right+.509f,2.741f}},.223f);
            m.surface=limeLamp;
            m.block(f,{{right-.329f,2.379f},{right+.329f,2.616f}},.208f,.267f);
        }
    }
    // A winged roundel in contrasting metal at the gable peak.
    m.surface=silver;
    air_sign::plane(m,f,0,y+rise*.444f,.043f,rise*.545f);
    for (float side:{-1.f,1.f}) for (int i=0;i<3;++i) {
        const float s=side*(3.624f-.426f*i);
        const auto centre=f.at(s,y+rise*.467f-.259f*i,.057f);
        m.quad(centre,f.right*(1.843f-.415f*i),f.up*.091f);
    }
    if (lod) return;
    m.surface=light;
    for (float x:{-6.428f,0.f,6.428f})
        m.block(f,{{x-1.517f,top+.105f},{x+1.517f,top+.234f}},.183f,.493f);
}

inline void roofTrusses(MeshBuilder& m,const Frame& f,float w,float y,float depth,int lod) {
    using namespace terminal;
    if (lod>=2) return;
    const auto trusses=repeatAlong(depth,8.35f);
    for (int i=0;i<trusses.count;++i) {
        const float d=-trusses.centre(i);
        m.surface=steel;
        m.block(f,{{-w,y-1.087f},{w,y-.913f}},d-.141f,d+.141f,kAllFaces);
        for (float x:{-9.78f,9.78f}) {
            m.surface=light;
            m.block(f,{{x-2.712f,y-1.223f},{x+2.712f,y-1.079f}},d-.112f,d+.112f,kAllFaces);
        }
        if (lod) continue;
        m.surface=silver;
        const auto webs=repeatAlong(2.f*w,2.246f);
        for (int j=0;j<webs.count;++j) {
            const float x=-w+webs.step*j;
            m.beam(f.at(x,y-(j%2 ? .043f : .979f),d-.049f),
                   f.at(x+webs.step,y-(j%2 ? .979f : .043f),d-.049f),f.up*.117f,f.out*.098f);
        }
    }
}

inline void hangar(MeshBuilder& m,const town::Airfield& a,const Hangar& h,int lod) {
    using namespace terminal;
    const float u=h.u, front=h.front, back=h.back, w=h.half, y=h.eave, rise=h.rise;
    const Surface walls{Material::CorrugatedSteel,a.military ? glm::vec3(.36f,.39f,.33f) : glm::vec3(.55f,.13f,.09f)};
    const Surface roof{Material::CorrugatedSteel,a.military ? glm::vec3(.3f,.32f,.3f) : glm::vec3(.42f,.43f,.44f)};
    const Surface mark=a.military ? orange : Surface{Material::TrimPaint,{.907f,.873f,.794f}};
    const float mid=(front+back)*.5f;
    const Frame face{{u,0,front},{-1,0,0},{0,1,0},{0,0,-1}};
    const Frame rear{{u,0,back}};
    m.surface=walls;
    m.block(rear,{{-w,0},{w,y}},-.3f,0,kNoBottom);
    const float dh=h.doorHalf,dy=h.doorHeight;
    m.block(face,{{-w,0},{-dh,y}},-.3f,0,kNoBottom);
    m.block(face,{{dh,0},{w,y}},-.3f,0,kNoBottom);
    m.block(face,{{-dh,dy},{dh,y}},-.3f,0,kAllFaces);
    for (float sign:{-1.f,1.f}) {
        const Frame side{{u+w*sign,0,mid},{0,0,-sign},{0,1,0},{sign,0,0}};
        hangarSide(m,side,(back-front)*.5f-.3f,y,walls,mark,lod);
    }
    m.surface=roof;
    m.gableRoof({u-w,front},{u+w,back},y,rise,false,.6f,&walls);
    hangarDoor(m,face,w,y,rise,a.military,air_sign::reversed(a),lod);
    roofTrusses(m,face,w-.323f,y,back-front,lod);
    m.surface=mark;
    m.face(rear,{{-w,y-3.84f},{w,y-3.332f}},.026f);
    if (lod>=2) return;
    for (float x:{-w+.127f,-w*.5f,0.f,w*.5f,w-.127f}) {
        m.surface=silver;
        m.block(rear,{{x-.111f,.016f},{x+.111f,y}},0,.186f);
    }
    m.surface=steel;
    m.block(rear,{{-w+.22f,y-3.194f},{w-.22f,y-.949f}},0,.096f);
    m.surface=mark;
    m.face(rear,{{-w+.26f,y-2.122f},{w-.26f,y-2.004f}},.115f);
}

} // namespace gen::airside
