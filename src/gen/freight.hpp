#pragma once
#include "gen/car_shape.hpp"

namespace gen::car_detail {
inline Shape freightShape(Model model) {
    if (model==Model::FreightTrailer)
        return {13.6f,2.50f,.49f,1.34f,.44f,1.25f,1.28f,1.25f,1.f,.8f,-.8f,-1.f,3.98f};
    Shape s{5.94f,2.46f,.51f,3.65f,.47f,1.64f,1.87f,1.06f,2.76f,2.41f,.59f,.38f,2.89f};
    s.tumble=.072f;
    s.endRound=.20f;
    s.rearGlass=false;
    s.tractor=true;
    return s;
}

inline void tractorTrim(MeshBuilder& m,int lod) {
    m.surface=kPaint;
    // Swept air deflector and the raised sleeper over the bunk.
    const auto start=m.vertices().size();
    m.box({0,3.212f,1.452f},{1.141f,.372f,.956f});
    auto& vertices=m.vertices();
    for (auto k=start;k<vertices.size();++k) {
        auto& v=vertices[k];
        if (v.pos.y>3.f) {
            v.pos.x*=.91f;
            if (v.pos.z>1.f) v.pos.z-=.94f;
        }
        if (v.normal.z>.9f) v.normal=glm::normalize(glm::vec3(0,.94f,.744f));
        else if (std::abs(v.normal.x)>.9f) v.normal=glm::normalize(v.normal+glm::vec3(0,.14f,0));
    }
    m.surface=kRubber;
    m.box({0,1.23f,-1.65f},{.58f,.124f,.46f});
    m.box({0,1.184f,2.967f},{.836f,.32f,.022f});
    if (lod) return;
    for (int i=0;i<5;++i) {
        m.surface=kMetal;
        m.box({0,.94f+.12f*i,3.f},{.815f,.012f,.014f});
    }
    for (float side : {-1.f,1.f}) {
        m.surface=kRubber;
        m.box({side*1.249f,2.37f,2.29f},{.11f,.026f,.03f});
        m.box({side*1.34f,2.15f,2.29f},{.085f,.24f,.043f});
        m.surface=kMetal;
        for (int i=0;i<3;++i)
            m.box({side*1.21f,.515f+.24f*i,.888f},{.062f,.027f,.336f});
        m.box({side*.99f,.77f,-.37f},{.242f,.306f,.68f});
    }
}

inline void freightBox(MeshBuilder& m,int lod) {
    constexpr Surface white{Material::TrimPaint,{.76f,.765f,.728f}};
    constexpr Surface frame{Material::TrimPaint,{.105f,.141f,.167f}};
    constexpr Surface amber{Material::Lamp,{1.f,.45f,.053f}};
    constexpr Surface red{Material::Lamp,{.95f,.032f,.024f}};
    m.surface=white;
    m.box({0,2.66f,0},{1.237f,1.31f,6.785f},lod ? kAllFaces : kNoBack);
    // Recess both door skins into the frame. Nothing directly behind
    // the panels can win the depth test from a following vehicle.
    const Frame rear{{0,0,-6.813f},{-1,0,0},{0,1,0},{0,0,-1}};
    if (!lod) {
        m.surface=kMetal;
        m.block(rear,{{-1.237f,1.35f},{1.237f,3.97f}},-.028f,0,kTop|kBottom|kLeft|kRight);
    }
    m.surface=frame;
    m.box({0,1.21f,-1.24f},{.75f,.127f,5.51f});
    for (auto z:{-3.58f,-4.92f}) {
        m.box({0,.49f,z},{1.13f,.106f,.103f});
        for (auto x:{-.74f,.74f}) m.box({x,.81f,z},{.136f,.32f,.11f});
    }
    m.box({0,.53f,-6.69f},{1.162f,.09f,.063f});
    for (float side : {-1.f,1.f}) {
        m.surface=frame;
        for (auto z:{-1.9f,.38f,2.77f})
            m.box({side*1.14f,1.f,z},{.044f,.28f,.047f});
        m.box({side*.84f,.89f,-6.65f},{.046f,.39f,.045f});
        m.box({side*1.183f,.722f,.48f},{.043f,.172f,2.66f});
        m.surface=kPaint;
        m.box({side*1.24f,1.72f,0},{.008f,.196f,6.72f});
        m.surface=red;
        m.box({side*.965f,1.204f,-6.78f},{.199f,.073f,.024f});
        if (lod) continue;
        m.surface=kMetal;
        for (float h : {1.36f,3.934f})
            m.box({side*1.237f,h,0},{.018f,.048f,6.8f});
        for (int i=0;i<19;++i)
            m.box({side*1.239f,2.906f,-6.7f+.744f*i},{.008f,.985f,.011f});
        const float x=side*.612f;
        const Rect panel{{x-.55f,1.457f},{x+.55f,3.807f}};
        m.insetFrame(rear,{{side<0 ? -1.237f : 0.f,1.35f},{side<0 ? 0.f : 1.237f,3.97f}},panel,.023f);
        m.surface=white;
        m.face(rear,panel,-.023f);
        m.surface=frame;
        for (float x : {.18f,.89f})
            m.box({side*x,2.632f,-6.830f},{.023f,1.213f,.021f});
        m.surface=amber;
        for (int i=0;i<7;++i)
            m.box({side*1.263f,1.355f,-6.365f+2.12f*i},{.01f,.025f,.064f});
    }
}
}
