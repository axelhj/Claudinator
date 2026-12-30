#pragma once

#include "gen/aircraft.hpp"
#include "gen/widebody_windows.hpp"
#include "gen/shapes.hpp"
#include "mesh.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gen::widebody {

inline const Surface pearl{Material::TrimPaint,{.93f,.95f,.97f}};
inline const Surface teal{Material::TrimPaint,{.026f,.23f,.30f}};
inline const Surface mint{Material::TrimPaint,{.08f,.75f,.68f}};
inline const Surface gold{Material::TrimPaint,{1.f,.64f,.08f}};
inline const Surface dark{Material::Rubber,{.06f,.074f,.095f}};
inline const Surface rim{Material::Aluminum,{.69f,.72f,.76f}};
inline const Surface alloy{Material::Aluminum,{.37f,.42f,.47f}};
inline const Surface window{Material::CarGlass,{.20f,.30f,.39f}};

inline Out gear(const CraftSpec& spec) {
    Out out;
    for (int i=0;i<kCraftWheels;++i) {
        const auto tyre=craftWheel(spec,i);
        const auto p=tyre.axle();
        const float side=i==1 ? 1.f : -1.f;
        const float top=i ? 4.12f : 2.96f;
        rod(out,p,{p.x,top,p.z},.127f,alloy);
        rod(out,{p.x,1.3f,p.z},{p.x,top,p.z},.17f,rim);
        rod(out,p,{p.x,top,p.z+1.6f},.081f,alloy);
        if (!i) continue;
        rod(out,p,{side*2.7f,top,p.z},.106f,alloy);
        rod(out,p-glm::vec3(0,0,1.65f),p+glm::vec3(0,0,1.65f),.148f,alloy);
    }
    return out;
}

// Spanwise sections carry a rounded leading edge, raised upper surface,
// narrow flap hinge and swept trailing edge. Both wings share the profile.
inline void wings(Out& out) {
    struct Section { float x,y,front,back,thickness; };
    constexpr Section sections[]={{2.1f,4.14f,10.6f,-6.8f,1.56f},{10.5f,4.61f,5.92f,-6.1f,1.05f},
                                 {19.5f,5.28f,1.12f,-8.55f,.61f},{31.f,6.6f,-7.f,-10.51f,.21f}};
    constexpr glm::vec2 profile[]={{0,0},{.038f,.29f},{.16f,.52f},{.43f,.53f},{.72f,.28f},
                                  {.735f,.26f},{1,.02f},{1,-.16f},{.39f,-.41f},{.08f,-.32f}};
    for (float side : {1.f,-1.f}) {
        const auto point = [side](const Section& s,glm::vec2 t) {
            return glm::vec3(side*s.x,s.y+t.y*s.thickness,glm::mix(s.front,s.back,t.x));
        };
        for (std::size_t k=1;k<std::size(sections);++k) {
            const auto& base=sections[k-1];
            const auto& tip=sections[k];
            const auto inside=.5f*(point(base,{.42f,0})+point(tip,{.42f,0}));
            for (std::size_t i=0;i<std::size(profile);++i) {
                const auto p=profile[i],q=profile[(i+1)%std::size(profile)];
                const auto a=point(base,p),b=point(base,q),c=point(tip,q),d=point(tip,p);
                const auto& surface=i==4 || i==6 ? alloy : i==0 || i>=7 ? rim : pearl;
                tri(out,a,b,c,inside,surface);
                tri(out,c,d,a,inside,surface);
                if (k+1==std::size(sections)) tri(out,c,d,point(tip,{.42f,0}),inside,teal);
            }
        }
        panel(out, {{side*30.96f,6.53f},{side*31.52f,8.48f},{-7.f,-10.52f},{-9.62f,-10.81f},
                    .19f,.095f,true},teal,false);
        const Surface lamp{Material::Lamp,side>0 ? glm::vec3(.99f,.03f,.02f) : glm::vec3(.02f,.81f,.23f)};
        rod(out,{side*30.9f,6.6f,-7.03f},{side*31.f,6.72f,-7.1f},.093f,lamp);
    }
}

inline void turbine(Out& out,float x,float y,float z) {
    const auto ring=[&](float at,float r) { return Ring{z+at,y,r,r,x}; };
    tube(out,{ring(-4.3f,.23f),ring(-3.52f,.93f),ring(-2.44f,1.08f)},alloy,20);
    tube(out,{ring(-3.04f,1.23f),ring(-2.3f,1.53f),ring(.84f,1.68f),ring(1.67f,1.6f)},teal,24);
    tube(out,{ring(1.63f,1.61f),ring(1.88f,1.54f),ring(1.95f,1.44f)},rim,24);
    tube(out,{ring(1.94f,1.35f),ring(1.97f,1.32f)},dark,24);
    const auto radial=[&](float t,float r,float dz) {
        return glm::vec3(x+std::sin(t)*r,y+std::cos(t)*r,z+dz);
    };
    for (int i=0;i<18;++i) {
        const float t=i*std::numbers::pi_v<float>/9.f;
        const auto a=radial(t,.26f,2.f), b=radial(t+.43f,1.28f,2.02f);
        const auto c=radial(t+.59f,1.29f,1.98f), d=radial(t+.32f,.26f,1.98f);
        tri(out,a,b,c,{x,y,z},alloy);
        tri(out,c,d,a,{x,y,z},alloy);
    }
    tube(out,{ring(1.97f,.38f),ring(2.23f,.27f),ring(2.39f,.08f)},rim,16);
    panel(out, {{x,y+1.16f},{x,y+2.34f},{z+.48f,z-3.1f},{z-1.42f,z-4.81f},.44f,.24f,true},pearl,false);
}

// Match the polygonal cross section of the cabin wall so trim and
// windows stay flush at the sill, door hinges and upper deck.
inline float section(float h,float width,int segments) {
    const float step=2.f*std::numbers::pi_v<float>/float(segments);
    const float t=step*std::floor(std::asin(h)/step);
    const float f=(h-std::sin(t))/(std::sin(t+step)-std::sin(t));
    return width*glm::mix(std::cos(t),std::cos(t+step),f);
}

inline float shell(float y) { return section((y-5.63f)/3.03f,3.17f,32); }

template<class Radius>
inline void cabinWindow(Out& out,float side,float centre,float z,float scale,Radius radius) {
    const auto point=[&](int k,float r,float lift) {
        const float t=k*std::numbers::pi_v<float>*.25f;
        const float y=centre+std::sin(t)*r*scale;
        return glm::vec3(side*(radius(y)+scale*lift),y,z+std::cos(t)*r*.72f*scale);
    };
    for (int k=0;k<8;++k) {
        const auto a=point(k,.27f,.022f),b=point(k+1,.27f,.022f);
        const auto c=point(k+1,.216f,.032f),d=point(k,.216f,.032f);
        const glm::vec3 inside(0,centre,z);
        tri(out,a,b,c,inside,alloy);
        tri(out,c,d,a,inside,alloy);
        tri(out,c,d,point(0,0,.033f),inside,window);
    }
}

inline void cabin(Out& out,float side) {
    const auto patch=[&](float y,float z,float h,float w,float lift,const Surface& s) {
        const auto p=[&](float at,float u) { return glm::vec3(side*(shell(at)+lift),at,u); };
        const auto a=p(y-h,z-w),b=p(y-h,z+w),c=p(y+h,z+w),d=p(y+h,z-w);
        tri(out,a,b,c,{0,y,z},s);
        tri(out,c,d,a,{0,y,z},s);
    };
    patch(4.81f,1.25f,.082f,21.73f,.011f,mint);
    patch(4.97f,1.25f,.038f,21.73f,.013f,gold);
    for (float door : kWidebodyDoors) {
        for (int part=0;part<6;++part) {
            const float y=4.82f+.36f*part;
            patch(y,door,.18f,.59f,.034f,alloy);
            patch(y,door,part==0 || part==5 ? .139f : .18f,.54f,.046f,pearl);
        }
        patch(6.23f,door,.17f,.11f,.064f,window);
        patch(5.56f,door,.045f,.17f,.072f,teal);
    }
    for (int i=0;i<48;++i) {
        const float z=-19.64f+i*.88f;
        bool open=true;
        for (float door : kWidebodyDoors) if (std::abs(z-door)<.86f) open=false;
        if (!open) continue;
        cabinWindow(out,side,6.16f,z,1.f,shell);
    }
}

inline void cockpit(Out& out,glm::vec3 eye,bool detailed) {
    MeshBuilder m(out);
    m.surface=dark;
    m.box({0,6.48f,28.64f},{1.59f,.28f,.27f});
    if (detailed) flight_deck::airliner(out,eye);
    else {
        m.box({0,6.02f,27.56f},{2.f,.08f,1.5f});
        // Conform the bulkhead to the rounded roof behind the seats.
        constexpr glm::vec3 centre(0,5.68f,26.12f);
        const auto edge=[&](int i) {
            const float a=i*std::numbers::pi_v<float>/16.f;
            return centre+glm::vec3(2.94f*std::cos(a),2.82f*std::sin(a),0);
        };
        for (int i=0;i<16;++i)
            tri(out,centre,edge(i),edge(i+1),centre-glm::vec3(0,0,1),dark);
    }
    m.box({0,6.34f,27.66f},{.22f,.33f,.98f});
    for (float side : {-1.f,1.f}) {
        const float x=side*eye.x;
        m.box({x,6.32f,27.51f},{.32f,.15f,.34f});
        if (detailed) {
            flight_deck::seat(m,x,6.57f,27.14f,.32f,false);
            m.surface=dark;
        } else m.box({x,6.74f,27.14f},{.32f,.54f,.12f});
        if (!detailed) continue;
        for (int i=0;i<3;++i) {
            const float p=side*(.29f+i*.39f);
            m.surface=alloy;
            m.box({p,6.51f,28.35f},{.184f,.163f,.021f});
            m.surface={Material::Lamp,{.035f,.09f,.12f}};
            m.box({p,6.51f,28.32f},{.163f,.146f,.012f});
            m.surface={Material::Lamp,{.14f,.74f,.79f}};
            for (int j=0;j<5;++j)
                m.box({p-.031f,6.39f+.049f*j,28.302f},{.072f+.015f*j,.006f,.002f});
        }
        m.surface=dark;
        rod(out,{x,6.21f,28.25f},{x,6.64f,28.06f},.027f,alloy);
        m.box({x,6.63f,28.04f},{.17f,.024f,.027f});
        for (float offset : {-.16f,.16f}) m.box({x+offset,6.68f,28.04f},{.02f,.07f,.025f});
    }
}

inline Out body(glm::vec3 eye,bool detailed) {
    Out out;
    // Seat the glare shield below the dashboard top to avoid a bright seam.
    const Canopy canopy{26.4f,30.5f,window,detailed,{1.44f,6.73f,eye.z+.93f}};
    Out shellMesh;
    tube(shellMesh,{{-32.4f,6.69f,.14f,.22f},{-30.5f,6.62f,.72f,.78f},{-26.f,6.1f,2.1f,2.07f},
              {-20.5f,5.63f,3.17f,3.03f},{23.f,5.63f,3.17f,3.03f},{26.4f,5.68f,3.f,2.91f},
              {28.f,5.60f,2.68f,2.55f},{30.5f,5.33f,1.91f,1.04f},
              {31.7f,5.14f,1.14f,.84f},{32.6f,5.02f,.15f,.15f}},pearl,32,&canopy);
    for (std::size_t i=0;i<shellMesh.size();i+=3) {
        const auto* t=shellMesh.data()+i;
        if (t->material==std::uint32_t(Material::CarGlass)) {
            glazing::windows(out,t,detailed,pearl,window);
            continue;
        }
        const float y=(t[0].pos.y+t[1].pos.y+t[2].pos.y)/3.f;
        for (int j=0;j<3;++j) {
            out.push_back(t[j]);
            if (y<4.4f) out.back().color=teal.tint;
        }
    }
    cockpit(out,eye,detailed);
    wings(out);
    for (float side : {-1.f,1.f}) {
        cabin(out,side);
        turbine(out,side*10.5f,2.63f,7.2f);
        turbine(out,side*19.5f,3.10f,2.61f);
    }
    panel(out, {{0,6.85f},{12.f,7.55f},{-20.4f,-26.3f},{-28.6f,-31.f},.65f,.21f},pearl);
    panel(out, {{0,6.5f},{0,18.3f},{-16.f,-30.6f},{-26.2f,-31.85f},.91f,.26f,true},teal,false);
    for (float side : {-1.f,1.f}) {
        const auto at=[&](float y,float z) { return glm::vec3(side*(.48f-.027f*(y-6.5f)),y,z); };
        const auto a=at(10.2f,-20.3f),b=at(12.1f,-21.82f),c=at(16.8f,-31.2f),d=at(14.1f,-31.1f);
        tri(out,a,b,c,{0,12,-25},mint);
        tri(out,c,d,a,{0,12,-25},mint);
        tri(out,at(10.22f,-20.3f),at(13.7f,-31.f),at(12.46f,-30.9f),{0,12,-25},gold);
    }
    return out;
}

} // namespace gen::widebody
