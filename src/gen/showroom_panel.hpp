#pragma once

#include "gen/showroom.hpp"
#include "gen/service_letters.hpp"

#include <cmath>

namespace gen::dealer {

using Shop=town::Showroom;
constexpr Surface graphite{Material::TrimPaint,{.049f,.059f,.073f}};
constexpr Surface light{Material::Lamp,{1.14f,1.08f,.96f}};
constexpr Surface enamel{Material::TrimPaint,{.923f,.941f,.908f}};
constexpr Surface silver{Material::Aluminum,{.708f,.761f,.796f}};
constexpr Surface brass{Material::Aluminum,{.883f,.587f,.239f}};
constexpr Surface slate{Material::TrimPaint,{.104f,.131f,.169f}};

inline Surface accent(Shop kind) {
    if (kind==Shop::Motorcycles) return {Material::TrimPaint,{1.f,.31f,.014f}};
    if (kind==Shop::Performance) return {Material::TrimPaint,{.82f,.022f,.016f}};
    if (kind==Shop::Classics) return {Material::TrimPaint,{.05f,.39f,.26f}};
    return {Material::TrimPaint,{.036f,.45f,.79f}};
}

inline void disc(MeshBuilder& m,const Frame& f,float x,float y,float z,float r,int n) {
    auto point=[&](int i) {
        const float a=i*6.2831853f/n;
        return glm::vec2(x+r*std::cos(a),y+r*std::sin(a));
    };
    auto p=point(0);
    for (int i=1;i<=n;++i) {
        const auto q=point(i);
        m.tri(f.at(x,y,z),f.at(p.x,p.y,z),f.at(q.x,q.y,z),{x,y},p,q);
        p=q;
    }
}

// Swept turbine on a wheel rim. Its hub, spokes and enamel inlay are
// layered in front of one another, including the small sign on the desk.
inline void wheel(MeshBuilder& m,const Frame& f,float x,float y,float z,float r,Shop shop,bool small) {
    const auto metal=shop==Shop::Classics ? brass : silver;
    const int n=small ? 12 : 24;
    m.surface=graphite;
    disc(m,f,x,y,z,r,n);
    m.surface=metal;
    disc(m,f,x,y,z+.008f,.801f*r,n);
    m.surface=slate;
    disc(m,f,x,y,z+.016f,.713f*r,n);
    m.surface=metal;
    const int count=shop==Shop::Classics ? 9 : shop==Shop::Motorcycles ? 3 : 5;
    for (int i=0;i<count;++i) {
        const float a=i*6.2831853f/count;
        const glm::vec2 dir(std::cos(a),std::sin(a)),side(-dir.y,dir.x),c(x,y);
        const float taper=shop==Shop::Classics ? .047f : .127f;
        m.polygon(f,{c+r*(.173f*dir-.059f*side),c+r*(.746f*dir-.023f*side),
                     c+r*(.727f*dir+taper*side),c+r*(.173f*dir+.059f*side)},z+.025f);
    }
    m.surface=accent(shop);
    disc(m,f,x,y,z+.033f,.218f*r,10);
    if (!small) {
        m.surface=metal;
        disc(m,f,x,y,z+.04f,.103f*r,8);
    }
}

inline void badge(MeshBuilder& m,const Frame& f,Shop shop,float z,float width) {
    const float r=width*.237f;
    for (int i=0;i<3;++i) {
        const float y=(.719f-i*.61f)*r;
        const float end=width*(1.f-i*.162f);
        const float rise=shop==Shop::Classics ? 0.f : .53f*r;
        m.surface=i ? accent(shop) : shop==Shop::Classics ? brass : light;
        for (float side:{-1.f,1.f}) {
            const float a=side*r*.662f,b=side*end;
            const glm::vec2 p(a,y-.347f*r),q(b-side*.265f*r,y-.198f*r+rise);
            const glm::vec2 s(a,y+.102f*r),t(b,y+.102f*r+rise);
            if (side>0) m.polygon(f,{p,q,t,s},z);
            else m.polygon(f,{q,p,s,t},z);
        }
    }
    wheel(m,f,0,0,z+.009f,r,shop,true);
}

inline void vehicleArt(MeshBuilder& m,const Frame& f,Shop shop,bool bike) {
    // Illustrated side elevation on the return walls. Keep all printing
    // inside the curb trim, leaving the full road width in front of the cars.
    m.surface=graphite;
    m.block(f,{{-5.213f,.526f},{5.213f,3.713f}},.012f,.056f);
    m.surface=slate;
    m.polygon(f,{{-3.907f,.583f},{2.31f,.583f},{4.958f,3.646f},{-1.259f,3.646f}},.065f);
    m.surface=accent(shop);
    for (int i=0;i<3;++i) {
        const float x=-4.957f+i*.481f;
        m.polygon(f,{{x,.614f},{x+.291f,.614f},{x+2.826f,3.62f},{x+2.535f,3.62f}},.074f);
    }
    m.surface=silver;
    m.face(f,{{-3.656f,.825f},{4.637f,.865f}},.083f);
    m.surface=shop==Shop::Classics ? brass : enamel;
    if (bike) {
        m.polygon(f,{{-2.834f,3.157f},{-.908f,2.426f},{-.462f,2.673f},{-2.172f,3.167f}},.092f);
        m.polygon(f,{{-2.04f,1.649f},{-.592f,1.48f},{-.264f,1.837f},{-1.724f,1.829f}},.101f);
        m.polygon(f,{{-.643f,1.471f},{.48f,1.412f},{1.128f,2.815f},{.47f,3.118f},
                     {-.281f,2.929f},{-.91f,2.614f}},.111f);
        m.polygon(f,{{1.942f,1.638f},{2.177f,1.773f},{1.134f,3.325f},{.865f,3.401f}},.122f);
        m.surface=accent(shop);
        m.polygon(f,{{-.735f,2.453f},{.819f,2.687f},{.601f,2.902f},{-.083f,2.849f}},.13f);
        m.surface=graphite;
        disc(m,f,-.126f,1.944f,.132f,.326f,14);
        m.surface=silver;
        disc(m,f,-.126f,1.944f,.141f,.219f,12);
        m.surface=light;
        m.polygon(f,{{1.533f,2.808f},{1.99f,2.808f},{1.651f,3.273f},{1.299f,3.311f}},.149f);
    } else {
        const bool open=shop==Shop::Classics;
        m.polygon(f,{{-3.236f,1.57f},{3.446f,1.57f},{3.272f,2.096f},{2.74f,2.268f},
                     {1.273f,2.484f},{-1.942f,2.592f},{-3.411f,2.324f}},.092f);
        if (!open) {
            m.polygon(f,{{-2.465f,2.383f},{1.604f,2.289f},{.258f,3.13f},
                         {-.732f,3.113f}},.101f);
            m.surface=slate;
            m.polygon(f,{{-1.744f,2.538f},{-.696f,2.507f},{-.587f,2.98f}},.113f);
        }
        m.surface=silver;
        m.polygon(f,{{1.287f,2.402f},{1.584f,2.411f},{.279f,3.162f},{.102f,3.122f}},.119f);
        m.surface=slate;
        m.polygon(f,{{-.529f,2.51f},{1.124f,2.462f},{.181f,2.983f},{-.442f,2.986f}},.13f);
        m.surface=accent(shop);
        m.polygon(f,{{-3.283f,1.697f},{3.457f,1.66f},{3.421f,1.81f},{-3.303f,1.914f}},.137f);
        m.surface={Material::Lamp,{1.24f,.045f,.021f}};
        m.face(f,{{-3.389f,2.109f},{-3.032f,2.231f}},.147f);
        m.surface=light;
        m.polygon(f,{{2.831f,2.006f},{3.368f,1.951f},{3.247f,2.101f},{2.667f,2.204f}},.148f);
    }
    for (float s:{-1.f,1.f}) {
        const float r=bike ? .813f : .696f;
        wheel(m,f,s*(bike ? 2.049f : 2.172f),.863f+r,.157f,r,shop,false);
    }
    m.surface=light;
    m.block(f,{{-4.771f,3.732f},{4.771f,3.784f}},.022f,.129f);
}

inline void fascia(MeshBuilder& m,const Placement& p,int lod) {
    const Frame front{{0,4.918f,p.footprint.max.y}};
    const auto trim=accent(p.showroom);
    for (float side:{-1.f,1.f}) {
        const float x=side*6.293f;
        m.surface=slate;
        m.block(front,{{x-2.807f,-.476f},{x+2.807f,.482f}},.122f,.188f);
        m.surface=trim;
        for (float shift:{-1.941f,1.941f}) {
            const float u=x+shift;
            m.face(front,{{u-.743f,-.049f},{u+.743f,.049f}},.199f);
            if (lod) continue;
            m.surface=silver;
            for (float dy:{-.191f,.18f})
                m.face(front,{{u-.737f,dy},{u+.737f,dy+.021f}},.204f);
            m.surface=trim;
        }
        badge(m,{front.at(x,0,0)},p.showroom,.21f,1.458f);
    }
    m.surface=graphite;
    m.block(front,{{-2.183f,-.787f},{2.183f,-.613f}},.036f,1.042f);
    m.surface=light;
    m.quad(front.at(0,-.799f,.795f),front.right*1.874f,front.out*.072f);
    // Folded metal returns and a darker kick plate on the service side.
    const float w=kShowHalf;
    const float b=p.footprint.min.y;
    for (int i:{-1,0,1}) {
        const float half=i ? kShowDepth*.5f : w;
        const Frame f=i ? Frame{{i*w,0,b+half},{0,0,float(-i)},{0,1,0},{float(i),0,0}} :
                          Frame{{0,0,b},{-1,0,0},{0,1,0},{0,0,-1}};
        m.surface=slate;
        m.block(f,{{-half,0},{half,.627f}},-.033f,.049f);
        m.surface=graphite;
        m.block(f,{{-half,3.633f},{half,4.551f}},-.022f,.098f);
        m.surface=trim;
        m.face(f,{{-half,3.701f},{half,3.927f}},.112f);
        if (lod) continue;
        const int n=i ? 8 : 13;
        for (int j=1;j<n;++j) {
            const float x=half*(2.f*j/n-1.f);
            m.surface=silver;
            m.block(f,{{x-.032f,.627f},{x+.032f,3.632f}},-.016f,.048f,kFront|kLeft|kRight);
        }
        if (i) {
            m.surface=graphite;
            m.block(f,{{-1.863f,1.311f},{1.863f,2.92f}},.013f,.064f);
            badge(m,{f.at(0,2.099f,0),f.right,f.up,f.out},p.showroom,.073f,1.528f);
        }
    }
}

} // namespace gen::dealer
