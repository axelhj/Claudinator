#pragma once

#include "gen/quay_shed.hpp"

#include <cmath>

namespace gen::quay {

constexpr Surface redBeacon{Material::Lamp,{1.27f,.071f,.021f}};
constexpr Surface fresh{Material::TrimPaint,{.919f,.921f,.887f}};
constexpr Surface rust{Material::TrimPaint,{.635f,.163f,.042f}};

inline void crane(MeshBuilder& m,float x,float y,float trolley,float lift,int number,int lod) {
    const Frame f{{x,y,0}};
    const char digits[]{char('0'+number/10),char('0'+number%10)};
    m.surface=charcoal;
    m.block(f,{{-3.54f,27.149f},{3.54f,30.819f}},43.183f,43.716f,kAllFaces);
    m.surface=fresh;
    lettering::text(m,f,0,29.f,43.762f,{digits,2},2.869f,false);
    for (float end:{-1.f,1.f}) {
        m.surface=redBeacon;
        m.box(f.at(end*5.f,64.564f,36.f),{.302f,.344f,.302f});
        m.surface=fresh;
        m.box(f.at(end*4.991f,37,100.816f),{.886f,1.399f,.304f});
    }
    if (lod>=2) return;

    // Machinery-room vents and the suspended operator's glazed cab.
    m.surface=charcoal;
    m.block(f,{{-6.381f,40.336f},{6.381f,42.849f}},-9.05f,-8.785f);
    m.surface=steel;
    for (float u:{-4.237f,0.f,4.237f})
        m.box(f.at(u,44.381f,-17.f),{1.414f,.623f,2.733f},kNoBottom);
    for (float end:{-1.f,1.f}) {
        m.surface=charcoal;
        for (float u:{2.878f,5.917f})
            m.box(f.at(u,34.428f,trolley+end*2.081f),{.098f,1.689f,.098f});
        m.surface=fresh;
        m.box(f.at(4.397f,35.81f,trolley+end*2.102f),{1.696f,.131f,.169f});
        m.surface=lamp;
        m.face(f,{{end*8.404f-1.189f,28.96f},{end*8.404f+1.189f,29.469f}},43.322f);
        m.surface=charcoal;
        m.box(f.at(end*4.458f,lift-.406f,trolley),{.321f,.138f,1.629f});
    }
    if (lod) return;
    m.surface=steel;
    for (int j=0;j<4;++j) {
        const float h=40.51f+j*.613f;
        m.block(f,{{-6.186f,h},{6.186f,h+.127f}},-8.812f,-8.595f,kFront|kBottom);
    }
    // Wheel bogies and chevrons on the truck side of every leg.
    for (float side:{-1.f,1.f}) for (float rail:{5.f,42.f}) {
        const Frame leg{f.at(side*11.f,0,rail)};
        m.surface=charcoal;
        for (int j=-1;j<=1;++j)
            m.quad(leg.at(.699f*j,3.f,1.249f),leg.right*.158f,leg.up*.837f+leg.right*.289f);
        m.surface=steel;
        m.block(leg,{{-3.49f,.543f},{3.49f,.877f}},1.359f,1.497f);
        m.surface=amber;
        for (float u:{-2.753f,2.753f})
            m.block(leg,{{u-.402f,.169f},{u+.402f,1.694f}},1.396f,1.51f);
        m.surface=redBeacon;
        m.face(leg,{{-.238f,1.18f},{.238f,1.544f}},1.44f);
    }
    m.surface=steel;
    for (float dx:{-.427f,.427f})
        m.box(f.at(-11.f+dx,15.731f,43.411f),{.059f,12.732f,.059f});
    for (float h=3.764f;h<28.4f;h+=.498f)
        m.face(f,{{-11.423f,h},{-10.577f,h+.067f}},43.428f);
    for (float u:{-5.f,5.f}) {
        m.surface=amber;
        m.box(f.at(u,35.337f,94.f),{.336f,.331f,.51f});
        m.surface=lamp;
        m.box(f.at(u,34.963f,94.f),{.284f,.059f,.442f});
    }
}

inline void tank(MeshBuilder& m,glm::vec3 base,float height,int number,int lod) {
    const Frame label{base,{.8660254f,0,-.5f},{0,1,0},{.5f,0,.8660254f}};
    const float y=.555f*height;
    m.surface=number<10 ? rust : charcoal;
    m.block(label,{{-2.41f,y-1.61f},{2.41f,y+1.61f}},10.367f,10.891f);
    m.surface=fresh;
    const char digits[]{char('0'+number/10),char('0'+number%10)};
    lettering::text(m,label,0,y,10.938f,{digits,2},2.131f,false);
    if (lod>=2) return;
    const auto ringPoint=[&](int i) {
        const float a=i*.392699082f;
        return base+glm::vec3{10.281f*std::sin(a),height+1.53f,10.281f*std::cos(a)};
    };
    m.surface=amber;
    for (int i=0;i<16;++i) {
        const auto a=ringPoint(i), b=ringPoint(i+1);
        m.quad((a+b)*.5f,(b-a)*.5f,{0,.056f,0});
        if (!lod) m.box(a-glm::vec3{0,.57f,0},{.052f,.608f,.052f},kNoBottom);
    }
    if (lod) return;
    // A broad inspection walkway across the tank roof to its hatch.
    m.surface=steel;
    m.box(base+glm::vec3{0,height+.49f,6.f},{.683f,.088f,4.855f},kNoBottom);
    m.surface=charcoal;
    m.box(base+glm::vec3{-3.65f,height+.563f,-2.f},{1.176f,.167f,.711f},kNoBottom);
}

inline void manifold(const auto& s,float x,float y) {
    // All pipework lies inside the four walls of the bund. The existing
    // truck lane along the back of the stacks stays completely open.
    for (float dz:{-.618f,.618f}) {
        const float v=-234.f+dz;
        s.box({x,y+1.673f,v},{50.637f,.227f,.218f},dz<0 ? rust : amber);
        for (int j=0;j<4;++j) {
            const float u=x+(j-1.5f)*26.f;
            s.box({u,y+1.673f,v+dz*1.684f},{.206f,.218f,1.055f},steel);
        }
    }
    for (int j=-3;j<=3;++j) s.box({x+j*16.f,y+.77f,-234.f},{.196f,.77f,.934f},concrete);
}

inline void floodlights(const auto& s,float x,float y,float z) {
    s.box({x,y+.618f,z},{.669f,.618f,.669f},concrete);
    s.box({x,y+12.778f,z},{.207f,11.594f,.207f},steel);
    s.part({x,y,z},[&](MeshBuilder& m) {
        m.surface=charcoal;
        m.box({x,y+24.57f,z},{3.161f,.678f,.417f});
        for (float side:{-1.f,1.f}) {
            const Frame f{{x,y,z},{side,0,0},{0,1,0},{0,0,side}};
            m.surface=lamp;
            for (float u:{-2.234f,-.739f,.739f,2.234f})
                m.face(f,{{u-.592f,24.121f},{u+.592f,25.012f}},.447f);
        }
        if (s.lod) return;
        m.surface=amber;
        m.box({x,y+1.714f,z},{.244f,.53f,.244f});
        m.surface=steel;
        for (float end:{-1.f,1.f})
            m.beam({x-.064f,y+22.508f,z-.067f},{x+end*1.874f,y+23.939f,z-.067f},
                   {.128f,0,0},{0,0,.141f});
    });
}

inline void quayside(const auto& s,float x,float y) {
    s.part({x,y,49.5f},[&](MeshBuilder& m) {
        const Frame f{{x,y,53.f}};
        m.surface=amber;
        for (int i=-2;i<2;++i) {
            const float u=9.f+i*18.f;
            m.face(f,{{u-.763f,-1.093f},{u+.763f,-.711f}},.949f);
        }
        if (s.lod>=2) return;
        // A ladder in the gap between each pair of rubber fenders.
        m.surface=steel;
        for (float u:{-.474f,.474f}) {
            m.box(f.at(u,-1.92f,.391f),{.057f,2.547f,.052f});
            m.box(f.at(u,.434f,-.081f),{.057f,.057f,.488f});
            m.box(f.at(u,.223f,-.516f),{.057f,.221f,.056f});
        }
        for (float h=.037f;h>-4.46f;h-=.389f)
            m.box(f.at(0,h,.391f),{.472f,.048f,.047f});
        for (float side:{-1.f,1.f}) {
            m.surface=charcoal;
            m.box(f.at(side*33.f,.228f,-.65f),{.218f,.227f,.212f},kNoBottom);
            m.surface=lamp;
            m.box(f.at(side*33.f,.478f,-.65f),{.181f,.062f,.177f},kNoBottom);
        }
    });
}

} // namespace gen::quay
