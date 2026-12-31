#pragma once

#include "gen/aircraft.hpp"
#include "gen/flight_deck.hpp"
#include "gen/shapes.hpp"

namespace gen::bomber {

inline constexpr float engine=kBomberEngine;
inline const Surface skin{Material::TrimPaint,{.32f,.35f,.23f}};
inline const Surface shade{Material::TrimPaint,{.23f,.27f,.18f}};
inline const Surface belly{Material::Aluminum,{.58f,.61f,.57f}};
inline const Surface gold{Material::TrimPaint,{.88f,.58f,.11f}};
inline const Surface glass{Material::CarGlass,{.43f,.57f,.62f}};
inline const Surface black{Material::Rubber,{.085f,.088f,.081f}};

inline CraftSpec spec() {
    CraftSpec s;
    s.mass=10200.f;
    s.vMax=128.f; s.vTakeoff=38.f; s.accel=4.8f;
    s.rollRate=.94f; s.pitchRate=.51f; s.yawRate=.32f;
    s.nose={0,0,5.25f}; s.mainL={engine,0,-.76f};
    s.strut=.76f; s.wheelR=.46f;
    s.hullCentre={0,2.38f,0}; s.hullHalf={1.f,1.19f,7.86f};
    s.wingCentre={0,2.39f,0}; s.wingHalf={12.f,.18f,1.94f};
    s.prop={engine,2.24f,3.54f};
    s.door={1.85f,0,4.35f}; s.eye={.39f,3.31f,4.37f};
    s.probes={{0,2.38f,7.97f},{0,2.85f,-8.f},{0,1.13f,-3.f},{0,1.2f,4.f}};
    for (float side:{-1.f,1.f}) {
        s.probes.emplace_back(12.f*side,2.82f,-.5f);
        s.probes.emplace_back(engine*side,.61f,3.54f);
        s.probes.emplace_back(3.83f*side,5.19f,-7.3f);
    }
    return s;
}

inline void cockpit(Out& out,const CraftSpec& s,bool detailed) {
    MeshBuilder m(out);
    if (detailed) {
        flight_deck::cabin(out,s.eye,2.32f,{3.07f,.86f,2.88f,3.29f,3.59f,.42f},
                           {4.05f,.89f,2.88f,3.35f,3.66f,.43f},
                           {4.89f,.85f,2.91f,3.32f,3.62f,.42f},false);
        m.surface=black;
        m.box({0,2.92f,5.19f},{.79f,.21f,.09f});
        for (int j=-3;j<=3;++j) {
            const float x=j*.195f;
            tube(out,{{5.078f,3.f,.071f,.071f,x},{5.101f,3.f,.078f,.078f,x}},belly,12);
            tube(out,{{5.07f,3.f,.063f,.063f,x},{5.081f,3.f,.063f,.063f,x}},black,12);
            rod(out,{x,3,5.063f},{x+.042f*std::sin(float(j)),3.03f,5.063f},.004f,gold);
        }
    }
    for (float side:{-1.f,1.f}) {
        if (detailed) flight_deck::seat(m,side*.4f,2.64f,4.22f,.52f,false);
        rod(out,{side*.58f,3.51f,4.85f},{side*.77f,2.88f,5.69f},.032f,shade);
        rod(out,{side*.93f,2.77f,4.04f},{side*.5f,3.61f,4.04f},.03f,shade);
        if (!detailed) continue;
        rod(out,{side*.39f,2.44f,4.91f},{side*.39f,2.89f,4.81f},.023f,black);
        rod(out,{side*.39f-.16f,2.89f,4.81f},{side*.39f+.16f,2.89f,4.81f},.023f,black);
    }
    rod(out,{0,3.79f,4.8f},{0,3.06f,5.86f},.024f,shade);
    m.surface=shade;
    m.box({0,3.74f,4.f},{.45f,.04f,.83f});
}

inline Out body(const CraftSpec& s,bool detailed) {
    Out out;
    const Canopy canopy{3.04f,5.85f,glass,detailed,{.79f,3.13f,5.26f}};
    tube(out,{{-8,2.92f,.12f,.15f},{-7,2.91f,.38f,.46f},{-4.8f,2.64f,.68f,.83f},
              {-2,2.42f,1,1.15f},{2.5f,2.42f,1,1.27f},{3.04f,2.42f,1,1.37f},
              {4.8f,2.42f,1,1.37f},{5.85f,2.38f,.9f,.62f,0,1.04f},
              {6.44f,2.33f,.79f,.58f,0,.89f}},skin,20,&canopy);
    for (auto& v:out) {
        if (v.pos.y<1.83f) v.color=belly.tint;
        if (!detailed) v.windowId=0;
    }
    tube(out,{{6.43f,2.22f,.79f,.73f},{7.18f,2.22f,.69f,.64f},
              {7.77f,2.25f,.42f,.41f},{7.98f,2.25f,.13f,.13f}},glass,16);
    for (float a=0;a<6.28f;a+=.7853982f) {
        const glm::vec3 spoke(std::cos(a),std::sin(a),0);
        rod(out,glm::vec3(0,2.22f,6.43f)+spoke*.76f,glm::vec3(0,2.22f,7.18f)+spoke*.69f,.021f,shade);
        rod(out,glm::vec3(0,2.22f,7.18f)+spoke*.69f,glm::vec3(0,2.25f,7.77f)+spoke*.42f,.021f,shade);
    }
    panel(out,{{.6f,2.35f},{4.25f,2.37f},{-2.27f,2.03f},{-1.94f,1.85f},.47f,.38f},skin);
    panel(out,{{4.25f,2.37f},{11.45f,2.82f},{-1.94f,1.85f},{-1.34f,.36f},.38f,.13f},skin);
    panel(out,{{11.45f,2.82f},{12,2.85f},{-1.34f,.36f},{-1.14f,.06f},.13f,.095f},gold);
    panel(out,{{4.25f,2.37f},{11.45f,2.82f},{-2.28f,-1.92f},{-1.58f,-1.33f},.22f,.082f},shade);
    panel(out,{{0,2.9f},{4.13f,3.12f},{-7.9f,-5.64f},{-7.82f,-6.47f},.21f,.09f},skin);
    MeshBuilder m(out);
    for (float side:{-1.f,1.f}) {
        const float x=engine*side,tail=3.83f*side;
        panel(out,{{tail,2.3f},{tail,4.82f},{-7.75f,-6.11f},{-8.f,-6.96f},.14f,.11f,true},shade,false);
        panel(out,{{tail,4.82f},{tail,5.2f},{-8.f,-6.96f},{-7.93f,-7.23f},.11f,.08f,true},gold,false);
        tube(out,{{-2.47f,2.15f,.14f,.2f,x},{-.65f,2.1f,.59f,.66f,x},
                  {2.89f,2.24f,.74f,.74f,x}},shade,16);
        tube(out,{{2.87f,2.24f,.755f,.755f,x},{3.24f,2.24f,.72f,.72f,x}},belly,16);
        tube(out,{{3.23f,2.24f,.66f,.66f,x},{3.31f,2.24f,.61f,.61f,x}},black,16);
        for (float a=0;a<6.28f;a+=.523599f) {
            const auto spoke=glm::vec3(std::cos(a),std::sin(a),0);
            const auto hub=glm::vec3(x,2.24f,3.32f);
            rod(out,hub+spoke*.23f,hub+spoke*.55f,.041f,shade);
        }
        rod(out,{x+.57f*side,1.85f,2.56f},{x+.75f*side,1.83f,1.48f},.085f,black);
        m.surface=glass;
        for (int i=0;i<4;++i) m.box({side*.987f,2.65f,-1.69f+i*.65f},{.028f,.16f,.19f});
        m.surface=shade;
        m.box({side*.24f,1.18f,.18f},{.23f,.056f,1.67f});
        m.surface=gold;
        m.box({side*1.004f,2.37f,1.27f},{.013f,.46f,.11f});
    }
    cockpit(out,s,detailed);
    return out;
}

inline Out prop(glm::vec3 hub) {
    Out out;
    tube(out,{{3.27f,hub.y,.22f,.22f,engine},{3.57f,hub.y,.24f,.24f,engine},
              {3.89f,hub.y,.055f,.055f,engine}},belly,12);
    for (int i=0;i<3;++i) {
        const float a=i*2.0943951f;
        const glm::vec3 d(std::cos(a),std::sin(a),0),u(-d.y,d.x,.23f),v(0,0,.026f);
        const auto blade=[&](float a,float b,float w,float t,const Surface& paint) {
            const auto p=hub+a*d,q=hub+b*d;
            hexa(out,{p-w*u-v,q-t*u-v,q+t*u-v,p+w*u-v,p-w*u+v,q-t*u+v,q+t*u+v,p+w*u+v},paint);
        };
        blade(.15f,.81f,.043f,.126f,black);
        blade(.81f,1.51f,.126f,.077f,black);
        blade(1.51f,1.64f,.077f,.056f,gold);
    }
    return out;
}

inline Out gear(const CraftSpec& s) {
    Out out;
    for (int i=0;i<kCraftWheels;++i) {
        const auto axle=craftWheel(s,i).axle();
        rod(out,axle,axle+glm::vec3(0,1.25f,0),.073f,belly);
        rod(out,axle+glm::vec3(0,.35f,0),axle+glm::vec3(0,1.08f,-.74f),.048f,shade);
    }
    return out;
}

}
