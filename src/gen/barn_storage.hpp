#pragma once

#include "gen/interior.hpp"

namespace gen::farm {

// A roll with its axis along the frame normal. Separate end discs keep
// the wrap and the cut ends distinct on both bales and machinery tyres.
inline void roll(MeshBuilder& m,const Frame& f,float radius,float half,Surface wall,Surface cap) {
    constexpr int n=12;
    const auto at=[&](int i,float z) {
        const float t=6.283185307f*i/n;
        return f.at(std::cos(t)*radius,std::sin(t)*radius,z);
    };
    for (int i=0;i<n;++i) {
        m.surface=wall;
        m.quad(at(i,-half),at(i+1,-half),at(i+1,half),at(i,half),
               {0,0},{.52f*radius,0},{.52f*radius,2*half},{0,2*half});
        m.surface=cap;
        for (float sign:{-1.f,1.f}) {
            const float z=sign*half;
            m.tri(f.at(0,0,z),at(i,z),at(i+(sign>0 ? 1 : -1),z),{0,0},{radius,0},{.866f*radius,.5f*radius});
        }
    }
}

inline void roundBales(MeshBuilder& m,glm::vec3 at) {
    constexpr Surface straw{Material::Cloth,{.801f,.612f,.337f}};
    constexpr Surface ends{Material::Cloth,{.619f,.444f,.217f}};
    constexpr Surface twine{Material::Cloth,{.342f,.237f,.133f}};
    for (int i=-1;i<=1;++i) {
        const Frame f{at+glm::vec3(.785f*i,i==0 ? 1.948f : .732f,0)};
        roll(m,f,.731f,.62f,straw,ends);
        for (float z:{-.37f,.37f}) roll(m,Frame{f.at(0,0,z)},.743f,.024f,twine,twine);
    }
}

inline void seeder(MeshBuilder& m,glm::vec3 at,std::uint64_t seed) {
    constexpr Surface chassis{Material::Aluminum,{.243f,.268f,.283f}};
    constexpr Surface tyre{Material::Rubber,{.084f,.093f,.104f}};
    constexpr Surface hub{Material::TrimPaint,{.868f,.728f,.254f}};
    const Surface enamel{Material::TrimPaint,seed%2 ? glm::vec3(.675f,.113f,.069f) : glm::vec3(.149f,.391f,.217f)};
    const Frame f{at};
    for (float side:{-1.f,1.f}) {
        const float x=side*1.632f;
        const Frame axle{f.at(x,.64f,-.41f),{0,0,-side},{0,1,0},{side,0,0}};
        roll(m,axle,.64f,.199f,tyre,tyre);
        roll(m,Frame{axle.at(0,0,.209f),axle.right,axle.up,axle.out},.358f,.064f,hub,hub);
        m.surface=chassis;
        m.box(axle.at(0,0,.31f),{.069f,.113f,.113f});
        m.beam(f.at(x*.78f-.067f,.603f,.387f),f.at(-.067f,.388f,2.284f),f.up*.133f,f.right*.134f);
    }
    m.surface=chassis;
    m.box(f.at(0,.64f,-.41f),{1.49f,.096f,.121f});
    m.box(f.at(0,.766f,-.22f),{1.423f,.102f,.854f});
    m.box(f.at(0,.449f,2.397f),{.142f,.063f,.183f});
    for (int i=-4;i<=4;++i) {
        const float x=i*.292f;
        m.beam(f.at(x-.055f,.724f,-.949f),f.at(x-.055f,.097f,-1.247f),f.right*.11f,f.out*.098f);
        m.box(f.at(x,.122f,-1.2f),{.095f,.056f,.2f});
    }
    m.surface=enamel;
    m.box(f.at(0,1.128f,-.205f),{1.29f,.282f,.534f});
    m.box(f.at(0,1.606f,-.205f),{1.726f,.224f,.728f});
    m.surface=hub;
    m.box(f.at(0,1.646f,-.205f),{1.744f,.048f,.739f},kRight|kLeft|kFront|kBack);
    m.surface=chassis;
    m.box(f.at(0,1.868f,-.205f),{1.804f,.046f,.797f},kNoBottom);
    for (float x:{-.84f,.84f}) {
        m.surface=tyre;
        m.box(f.at(x,1.937f,-.205f),{.754f,.043f,.683f},kNoBottom);
        m.surface=hub;
        m.box(f.at(x,2.019f,.293f),{.193f,.048f,.047f},kNoBottom);
    }
}

inline void rafters(MeshBuilder& m,const InteriorFloor& room,bool steel) {
    const auto& box=room.bounds;
    const auto c=box.centre(),half=.5f*box.size();
    const float top=room.top;
    const int count=std::max(3,int(box.size().y/3.3f)+1);
    const int bays=int(std::round(box.size().y/room.facade.bay));
    for (int j=0;j<count;++j) {
        const float z=glm::mix(box.min.y+.394f,box.max.y-.394f,float(j)/(count-1));
        bool atWindow=false;
        for (int i=0;i<bays;++i)
            atWindow|=std::abs(z-box.min.y-room.facade.bay*(i+.5f))<.741f;
        m.surface=steel ? Surface{Material::Aluminum,{.281f,.325f,.329f}} :
                          Surface{Material::TrimPaint,{.332f,.189f,.081f}};
        m.box({c.x,top-.25f,z},{half.x-.15f,.12f,.098f});
        for (float side:{-1.f,1.f}) {
            const float x=c.x+side*(half.x-.29f);
            if (!atWindow) m.box({x,top*.5f,z},{.1f,top*.5f-.16f,.098f});
            m.beam({x,top-1.144f,z-.061f},{x-side,top-.31f,z-.061f},{0,.134f,0},{0,0,.122f});
        }
        if (j==0 || j+1==count) continue;
        m.box({c.x,top-.506f,z},{.025f,.154f,.025f});
        m.box({c.x,top-.716f,z},{.311f,.061f,.211f});
        m.surface={Material::Lamp,{.939f,.794f,.521f}};
        m.box({c.x,top-.828f,z},{.214f,.069f,.159f},kAllFaces&~kTop);
    }
}

} // namespace gen::farm
