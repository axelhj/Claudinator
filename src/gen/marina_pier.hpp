#pragma once

#include "gen/quay_shed.hpp"
#include "harbour.hpp"

#include <cmath>

namespace gen::pontoon {

constexpr Surface boards{Material::FloorBoards,{.696f,.531f,.373f}};
constexpr Surface timber{Material::Clapboard,{.417f,.321f,.218f}};
constexpr Surface blue{Material::TrimPaint,{.049f,.263f,.369f}};
constexpr Surface cream{Material::TrimPaint,{.95f,.902f,.747f}};
constexpr Surface red{Material::TrimPaint,{.846f,.129f,.053f}};
constexpr Surface rope{Material::Cloth,{.813f,.731f,.548f}};
constexpr float floating=.83f;

inline void ring(MeshBuilder& m,const Frame& f,float radius) {
    for (int i=0;i<16;++i) {
        const auto axis=[&](int j) {
            const float a=j*.392699082f;
            return std::cos(a)*f.right+std::sin(a)*f.up;
        };
        const auto a=axis(i), b=axis(i+1);
        m.surface=i%4==0 ? cream : red;
        const auto p=f.origin+radius*a, q=f.origin+radius*b;
        const auto r=f.origin+radius*.608f*b, u=f.origin+radius*.608f*a;
        m.quad(p,q,r,u,{0,0},{.4f,0},{.4f,.4f},{0,.4f});
        m.quad(q,p,p-f.out*.085f,q-f.out*.085f,{0,0},{.4f,0},{.4f,.11f},{0,.11f});
    }
}

inline void sign(const auto& s,float u,float y,char letter) {
    using namespace quay;
    const auto at=glm::vec3{u-2.536f,y,6.311f};
    s.box(at+glm::vec3{0,1.764f,0},{.143f,1.764f,.146f},blue);
    s.box(at+glm::vec3{0,2.658f,0},{.621f,.668f,.164f},blue);
    s.part(at,[&](MeshBuilder& m) {
        for (float end:{-1.f,1.f}) {
            const Frame f{at,{end,0,0},{0,1,0},{0,0,end}};
            m.surface=lamp;
            lettering::text(m,f,0,2.709f,.182f,{&letter,1},.876f,false);
            m.surface=amber;
            m.face(f,{{-.608f,2.071f},{.608f,2.163f}},.182f);
            if (!s.lod)
                ring(m,{f.at(0,1.197f,.24f),f.right,f.up,f.out},.434f);
        }
        m.surface=steel;
        m.box(at+glm::vec3{0,3.546f,0},{.272f,.063f,.26f});
        m.surface=lamp;
        m.box(at+glm::vec3{0,3.698f,0},{.206f,.108f,.202f},kNoBottom);
    });
}

inline void gangway(const auto& s,float x,float deck) {
    using namespace quay;
    s.ramp(x,8.4f,22.f,deck,floating);
    const auto point=[&](float dx,float dy,float t) {
        return glm::vec3{x+dx,glm::mix(deck,floating,t)+dy,8.4f+13.6f*t};
    };
    for (float edge:{-1.583f,1.583f})
        for (int i=0;i<=4;++i)
            s.box(point(edge,.526f,.25f*i),{.049f,.546f,.059f},steel);
    s.part(point(0,0,.5f),[&](MeshBuilder& m) {
        for (float edge:{-1.583f,1.583f}) {
            m.surface=blue;
            m.beam(point(edge-.068f,1.012f,0),point(edge-.068f,1.012f,1),{.136f,0,0},{0,.089f,0});
            m.beam(point(edge-.067f,-.163f,0),point(edge-.067f,-.163f,1),{.134f,0,0},{0,.264f,0});
            if (s.lod>=2) continue;
            m.surface=steel;
            m.beam(point(edge-.036f,.536f,0),point(edge-.036f,.536f,1),{.072f,0,0},{0,.057f,0});
        }
        if (s.lod) return;
        // Tread strips follow the actual gradient all the way down.
        m.surface=rubber;
        const auto slope=(point(0,0,0)-point(0,0,1))*.00167f;
        for (int i=1;i<30;++i)
            m.quad(point(0,.009f,float(i)/30),{1.486f,0,0},slope);
    });
}

inline void finger(const auto& s,float x,float z) {
    using namespace quay;
    // The branch ends abut the central planks, eliminating the old
    // overlapping top faces while keeping the same walking surface.
    for (float side:{-1.f,1.f}) {
        const float u=x+side*4.99f;
        s.box({u,floating-.2f,z},{3.41f,.20f,.76f},boards);
        const auto pile=glm::vec3{x+side*7.8f,.35f,z};
        s.box(pile,{.15f,1.4f,.15f},timber);
        s.part(pile,[&](MeshBuilder& m) {
            m.surface=cream;
            m.box(pile+glm::vec3{0,1.273f,0},{.182f,.169f,.182f},kNoBottom);
            m.surface=side>0 ? blue : red;
            m.box(pile+glm::vec3{0,1.258f,0},{.192f,.051f,.192f});
            if (s.lod>=2) return;
            m.surface=lamp;
            m.box(pile+glm::vec3{0,1.499f,0},{.104f,.073f,.104f},kNoBottom);
            m.surface=rubber;
            for (float dz:{-.778f,.778f})
                m.box({u,.667f,z+dz},{3.364f,.091f,.061f});
            if (s.lod) return;
            for (float end:{-1.f,1.f}) {
                const float p=u+end*1.527f;
                m.surface=steel;
                m.box({p,.878f,z+.569f},{.066f,.058f,.044f},kNoBottom);
                m.box({p,.957f,z+.569f},{.223f,.033f,.047f});
            }
            m.surface=timber;
            for (int i=-4;i<=4;++i)
                m.quad({u+.741f*i,.839f,z},{.017f,0,0},{0,0,-.743f});
        });
    }
}

inline void pier(const auto& s,float x,float deck,char code) {
    using namespace quay;
    sign(s,x,deck,code);
    gangway(s,x,deck);
    s.box({x,floating-.21f,52.f},{1.58f,.21f,30.f},boards);
    for (float z:{48.f,78.f}) for (float edge:{-1.443f,1.443f}) {
        const glm::vec3 p{x+edge,-.4f,z};
        s.box(p,{.138f,2.5f,.138f},timber);
        s.part(p,[&](MeshBuilder& m) {
            m.surface=cream;
            m.box(p+glm::vec3{0,2.363f,0},{.167f,.167f,.167f});
            m.surface=blue;
            m.box(p+glm::vec3{0,2.164f,0},{.156f,.057f,.156f});
            if (s.lod) return;
            m.surface=rope;
            for (int i=0;i<3;++i)
                m.box(p+glm::vec3{0,1.655f+.071f*i,0},{.173f,.026f,.17f});
        });
    }
    s.part({x,floating,52.f},[&](MeshBuilder& m) {
        m.surface=cream;
        for (float edge:{-1.483f,1.483f})
            m.quad({x+edge,.842f,52.f},{.048f,0,0},{0,0,-29.89f});
        if (s.lod>=2) return;
        m.surface=timber;
        for (int j=0;j<39;++j)
            m.quad({x,.838f,22.608f+j*1.537f},{1.412f,0,0},{0,0,-.021f});
    });
    for (int i=0;i<town::kMarinaBerthRows;++i) finger(s,x,town::marinaFinger(i));
}

} // namespace gen::pontoon
