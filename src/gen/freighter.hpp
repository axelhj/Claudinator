#pragma once

#include "gen/intermodal.hpp"
#include "rng.hpp"

namespace gen::freighter {

constexpr Surface hullWhite{Material::TrimPaint,{.861f,.872f,.819f}};
constexpr Surface steel{Material::Aluminum,{.472f,.513f,.532f}};
constexpr Surface bridgeGlass{Material::Glass,{.089f,.198f,.237f}};
constexpr Surface orange{Material::TrimPaint,{.978f,.247f,.032f}};
constexpr Surface crimson{Material::Lamp,{1.27f,.087f,.028f}};
constexpr Surface green{Material::Lamp,{.077f,1.044f,.307f}};
constexpr Surface runningLight{Material::Lamp,{1.24f,1.132f,.941f}};

// Follow the hull samples exactly, including their rise at bow and stern.
inline void rail(MeshBuilder& m,glm::vec3 a,glm::vec3 b,float side,int lod) {
    const auto mid=(a+b)*.5f, span=(a-b)*(.5f*side);
    m.surface=hullWhite;
    m.quad(mid+glm::vec3{0,.146f,0},span,{0,.167f,0});
    if (lod>=2) return;
    m.quad(mid+glm::vec3{0,1.073f,0},span,{0,.062f,0});
    if (lod) return;
    m.box(a+glm::vec3{0,.676f,0},{.047f,.444f,.043f},kNoBottom);
    m.surface=steel;
    m.quad(mid+glm::vec3{0,.691f,0},span,{0,.038f,0});
}

inline void lifeboat(MeshBuilder& m,float side,int lod) {
    const float x=9.699f*side;
    m.surface=orange;
    m.box({x,10.433f,-47},{.949f,.549f,2.966f});
    m.box({x,11.233f,-47.47f},{.813f,.372f,1.955f});
    m.surface=intermodal::dark;
    m.box({x,10.672f,-47},{.979f,.089f,2.997f});
    if (lod) return;
    const Frame f{{x,10.616f,-47},{0,0,-side},{0,1,0},{side,0,0}};
    for (int j=-1;j<=1;++j) {
        const float u=1.054f*j+.47f*side;
        m.face(f,{{u-.361f,.381f},{u+.361f,.847f}},.828f);
    }
    m.surface=hullWhite;
    for (float end:{-1.f,1.f}) {
        const float z=-47.f+end*2.347f;
        m.beam({side*8.224f,9.118f,z-.099f},{side*10.528f,9.807f,z-.099f},{0,.214f,0},{0,0,.198f});
        m.beam({side*8.191f,11.87f,z-.091f},{side*10.112f,12.747f,z-.091f},{0,.173f,0},{0,0,.182f});
        m.box({x,11.721f,z},{.044f,.861f,.044f});
    }
}

inline void mast(MeshBuilder& m,int lod) {
    m.surface=hullWhite;
    m.box({0,24.3f,-47.f},{.255f,4.213f,.251f},kNoBottom);
    m.box({0,25.407f,-47.f},{3.71f,.127f,.126f});
    m.surface=crimson;
    m.box({0,28.739f,-47.f},{.251f,.231f,.25f});
    if (lod>=2) return;
    m.surface=steel;
    m.box({0,27.817f,-47.f},{1.856f,.118f,.492f});
    for (float side:{-1.f,1.f}) {
        m.surface=steel;
        m.beam({2.56f*side,20.294f,-47.104f},{0,25.51f,-47.104f},{.181f,0,0},{0,0,.201f});
        m.box({5.713f*side,21.153f,-48.171f},{.154f,.927f,.151f});
        m.surface=hullWhite;
        m.cylinder({5.713f*side,22.038f,-48.171f},.771f,.959f,8);
        m.surface=side<0 ? green : crimson;
        m.box({10.189f*side,20.73f,-40.163f},{.211f,.347f,.216f},kNoBottom);
    }
    m.surface=hullWhite;
    m.box({0,8.874f,67.63f},{.106f,3.54f,.119f},kNoBottom);
    m.box({0,11.609f,67.63f},{1.448f,.083f,.073f});
    m.surface=runningLight;
    m.box({0,12.59f,67.63f},{.203f,.189f,.198f});
}

inline void bridge(MeshBuilder& m,glm::vec3 paint,int lod) {
    m.surface=hullWhite;
    m.box({0,11.f,-47.f},{8.297f,5.811f,7.989f},kNoBottom);
    m.box({0,16.911f,-47.f},{10.583f,.374f,8.436f});
    m.surface=bridgeGlass;
    m.box({0,18.483f,-47.f},{9.81f,1.279f,7.711f},kNoBottom);
    m.surface=hullWhite;
    m.box({0,19.998f,-47.f},{10.569f,.392f,8.426f});
    m.surface={Material::TrimPaint,paint};
    m.box({0,16.61f,-47.f},{10.603f,.111f,8.451f});
    // A solid funnel leads into the machinery aft of the accommodation.
    m.box({-3.5f,13.6f,-61.f},{2.2f,8.4f,2.2f});
    m.surface=intermodal::dark;
    m.box({-3.5f,21.3f,-61.f},{2.27f,.76f,2.27f});
    m.surface=hullWhite;
    m.box({-3.5f,18.792f,-61.f},{2.226f,.531f,2.226f});
    for (float side:{-1.f,1.f}) lifeboat(m,side,lod);
    mast(m,lod);
    if (lod>=2) return;
    m.surface=intermodal::dark;
    for (float x:{-4.44f,-2.56f}) m.cylinder({x,22.f,-61.f},.68f,1.18f,8);
    for (float h:{8.879f,12.59f}) {
        m.surface=hullWhite;
        m.box({0,h,-47.f},{8.627f,.154f,8.248f});
        m.surface=steel;
        m.box({0,h-.127f,-47.f},{8.651f,.046f,8.271f});
    }
    for (const auto& wall:footprintWalls({-8.296f,-54.993f},{8.296f,-39.007f},0)) {
        const auto& f=wall.frame;
        const auto n=repeatAlong(wall.width,1.89f);
        for (int i=0;i<n.count;++i) {
            const float x=n.centre(i);
            m.surface=bridgeGlass;
            for (float y:{7.346f,10.997f,14.706f})
                m.face(f,{{x-.439f,y-.394f},{x+.439f,y+.394f}},.032f);
        }
    }
    if (lod) return;
    m.surface=hullWhite;
    for (const auto& wall:footprintWalls({-9.824f,-54.731f},{9.824f,-39.269f},0)) {
        const auto& f=wall.frame;
        const auto n=repeatAlong(wall.width,2.473f);
        for (int i=0;i<n.count;++i) {
            const float x=n.step*i;
            m.block(f,{{x-.076f,17.221f},{x+.076f,19.716f}},-.033f,.135f);
        }
        m.face(f,{{0,17.231f},{wall.width,17.632f}},.043f);
    }
    // Mooring winches on the rising foredeck.
    for (float x:{-4.213f,4.213f}) {
        m.surface=steel;
        m.cylinder({x,5.319f,61.483f},1.472f,.411f,10);
        m.surface=intermodal::dark;
        m.cylinder({x,5.726f,61.483f},.944f,1.151f,10);
        m.surface=orange;
        m.cylinder({x,6.851f,61.483f},1.147f,.22f,10);
    }
}

inline void holds(MeshBuilder& m,Rng& r,std::uint64_t seed,int lod) {
    for (int row=-2;row<=2;++row) for (int col=0;col<7;++col) {
        const auto tiers=2+r.below(3);
        for (unsigned tier=0;tier<tiers;++tier) {
            const Frame f{{3.75f*row,6.46f+tier*2.52f,-28.f+col*12.25f},{0,0,1},{0,1,0},{-1,0,0}};
            unsigned visible=0;
            if (tier+1==tiers) visible|=kTop;
            if (row==-2) visible|=kFront;
            if (row==2) visible|=kBack;
            if (col==0) visible|=kLeft;
            if (col==6) visible|=kRight;
            const auto key=rng::hash(seed,row,col,tier);
            intermodal::container(m,f,1.26f,1.19f,r.pick(intermodal::colours),visible,key,lod);
        }
    }
}

} // namespace gen::freighter
