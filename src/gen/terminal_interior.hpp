#pragma once

#include "gen/airfield_letters.hpp"
#include "gen/plant_parts.hpp"
#include "gen/terminal.hpp"

#include <cmath>

namespace gen::terminal {

constexpr Surface oak{Material::FloorBoards,{.86f,.57f,.34f}};
constexpr Surface graphite{Material::TrimPaint,{.034f,.055f,.077f}};
constexpr Surface amber{Material::Lamp,{1.44f,.83f,.19f}};

inline Frame backFace(const Frame& f) { return {f.origin,-f.right,f.up,-f.out}; }

inline void dispenser(MeshBuilder& m,const town::Airfield& a,int lod) {
    const auto at=town::travel::kiosk(a);
    const Frame f{{float(at.x),town::largeAirport(a) ? .08f : 0.f,float(at.y)}};
    const bool mirror=air_sign::reversed(a);
    m.surface=light;
    lettering::text(m,f,0,2.67f,-.089f,"TICKETS",.46f,mirror);
    lettering::text(m,backFace(f),0,2.67f,.291f,"TICKETS",.46f,mirror);
    if (lod) return;

    // Face the small screen and ticket return towards the arrival point.
    m.surface=graphite;
    const float dir=mirror ? -1.f : 1.f;
    m.face(f,{{-.373f,1.169f},{.373f,1.641f}},.392f);
    m.surface=cyan;
    air_sign::plane(m,f,-.22f*dir,1.405f,.398f,.236f);
    for (int i=0;i<4;++i) {
        const float x=(.128f-.012f*i)*dir, w=.188f-.012f*i;
        m.face(f,{{x-w,1.486f-.061f*i},{x+w,1.511f-.061f*i}},.398f);
    }
    m.surface=light;
    m.block(f,{{-.297f,.907f},{-.052f,.949f}},.411f,.477f);
    for (float side:{-1.f,1.f}) {
        const Frame end{f.origin,-side*f.out,f.up,side*f.right};
        m.surface=yellow;
        m.face(end,{{-.34f,.286f},{.34f,.362f}},.559f);
        m.surface=light;
        air_sign::plane(m,end,0,1.45f,.559f,.48f);
    }
}

// Airport wayfinding is printed on the boards themselves. Lay out the
// three check-in positions in physical desk order on either handedness.
inline void counters(MeshBuilder& m,const Frame& hall,float sign,bool mirror,int lod) {
    const float dir=mirror ? -1.f : 1.f;
    const Frame board{hall.at(13.1f*sign,4.37f,-3.88f)};
    m.surface=amber;
    m.face(board,{{-4.28f,.909f},{4.28f,1.08f}},.014f);
    air_sign::plane(m,board,-2.015f*dir,.38f,.016f,.791f);
    m.surface=light;
    lettering::text(m,board,.425f*dir,.377f,.016f,"CHECK IN",.668f,mirror);
    const Frame mat{hall.at(13.1f*sign,.093f,-1.98f),hall.right,-hall.out,hall.up};
    m.surface=graphite;
    m.face(mat,{{-4.43f,-1.15f},{4.43f,1.15f}});
    m.surface=yellow;
    m.face(mat,{{-4.43f,-1.1f},{4.43f,-1.024f}},.007f);
    for (int i=-1;i<=1;++i) {
        const float x=i*3.1f;
        m.surface=blue;
        m.face(board,{{x-.855f,-.919f},{x+.855f,-.073f}},.014f);
        if (!lod) {
            const char id[]={sign*dir<0 ? 'A':'B',char('2'+(mirror ? -i:i))};
            m.surface=light;
            lettering::text(m,board,x,-.489f,.024f,{id,2},.515f,mirror);
            m.surface=cyan;
            m.face(board,{{x-.855f,-.975f},{x+.855f,-.92f}},.014f);
        }
        const float u=13.1f*sign+x;
        m.surface=oak;
        m.block(hall,{{u-1.071f,.238f},{u+1.071f,1.084f}},-3.355f,-3.299f);
        m.surface=light;
        m.face(hall,{{u-1.061f,.218f},{u+1.061f,.251f}},-3.281f);
        if (lod) continue;
        m.surface=graphite;
        for (int j=-3;j<=3;++j) {
            const float p=u+.269f*j;
            m.face(hall,{{p-.009f,.258f},{p+.009f,1.07f}},-3.292f);
        }
        m.surface=steel;
        air_sign::plane(m,hall,u,1.57f,-3.919f,.243f);
    }
    if (lod) return;
    for (float end:{-1.f,1.f}) {
        const float x=13.1f*sign+1.55f*end;
        m.surface=graphite;
        m.box(hall.at(x,.539f,-4),{.313f,.026f,.806f},kNoBottom);
        m.surface=silver;
        for (int j=-6;j<=6;++j)
            m.quad(hall.at(x,.576f,-4+.123f*j),{.295f,0,0},{0,0,-.045f});
        m.surface=yellow;
        m.face(hall,{{x-.32f,.423f},{x+.32f,.49f}},-3.178f);
    }
}

inline void planter(MeshBuilder& m,const Frame& hall,float x,float z,int lod) {
    const auto centre=hall.at(x,.677f,z);
    m.surface=steel;
    m.box(centre,{1.329f,.061f,.613f},kNoBottom);
    m.surface={Material::TrimPaint,{.109f,.066f,.032f}};
    m.quad(centre+glm::vec3{0,.073f,0},{1.247f,0,0},{0,0,-.533f});
    // Thin jointed fronds. Their texture coordinates run root to tip,
    // with the spine along v=.5, matching the outdoor palm cutout.
    const auto id=m.windowId;
    for (int plantIndex=-1;plantIndex<=1;++plantIndex) {
        const float h=plantIndex ? .77f : 1.24f;
        const auto root=centre+glm::vec3{.763f*plantIndex,.048f,0};
        const int leaves=lod ? 4 : 9;
        for (int i=0;i<leaves;++i) {
            const float a=2.4f*i+plantIndex+x*z;
            const glm::vec3 axis{std::cos(a),0,std::sin(a)};
            const glm::vec3 span{-.181f*axis.z,0,.181f*axis.x};
            const float r=float(i)/leaves;
            const auto peak=root+h*(glm::vec3{0,1.12f-.412f*r,0}+axis*(.098f+.386f*r));
            const auto tip=peak+h*(axis*(.162f+.249f*r)+glm::vec3{0,.168f-.361f*r,0});
            m.surface={Material::Leaves,{.72f-.302f*r,1.15f-.27f*r,.51f+.203f*r}};
            m.windowId=plant::kFrond|(std::uint32_t(i)<<8);
            const auto frond=[&](glm::vec3 p,glm::vec3 q,float u,float v) {
                m.quad(p-span,q-span,q+span,p+span,{u,0},{v,0},{v,1},{u,1});
            };
            if (lod) frond(root,tip,0,1);
            else { frond(root,peak,0,.62f); frond(peak,tip,.62f,1); }
        }
    }
    m.windowId=id;
}

inline void furnishings(MeshBuilder& m,const Frame& h,bool mirror,int lod) {
    for (float side:{-1.f,1.f}) {
        counters(m,h,side,mirror,lod);
        for (float z:{-9.78f,9.78f}) {
            planter(m,h,side*7.69f,z,lod);
            planter(m,h,side*19.69f,z,lod);
        }
        m.surface=graphite;
        m.quad(h.at(0,.092f,side*10.386f),{2.804f,0,0},{0,0,-1.454f});
        m.quad(h.at(side*34.447f,.092f,0),{1.403f,0,0},{0,0,-2.804f});
        if (lod) continue;
        // Dark tile borders pick out both unobstructed walking routes.
        m.surface=steel;
        m.quad(h.at(side*2.7f,.092f,0),{.064f,0,0},{0,0,-8.92f});
        m.quad(h.at(side*17.9f,.092f,2.709f),{15.1f,0,0},{0,0,-.063f});
        for (float z:{-5.8f,5.8f}) {
            m.surface=silver;
            m.box(h.at(side*26,.496f,z),{4.331f,.046f,.336f},kNoBottom);
            for (int j=-5;j<=5;j+=2) {
                const float x=side*26.f+.77f*(j-.5f);
                m.box(h.at(x,.712f,z),{.029f,.177f,.058f});
                m.box(h.at(x,.871f,z),{.039f,.028f,.279f});
            }
        }
    }
}
} // namespace gen::terminal
