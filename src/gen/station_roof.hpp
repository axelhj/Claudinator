#pragma once

#include "gen/facility_finish.hpp"

namespace gen::facility {

inline void helipad(MeshBuilder& m,float h,int lod) {
    // All markings share the same plane orientation and follow the edge
    // of the pad. Joined ring segments replace overlapping tangent boxes.
    const Frame f{{0,h,-.5f},{1,0,0},{0,0,-1},{0,1,0}};
    m.surface={Material::Asphalt,{.217f,.218f,.23f}};
    m.cylinder(f.origin,6,.04f,lod==0 ? 56 : lod==1 ? 32 : 12);
    if (lod>=2) return;
    const int n=lod ? 32 : 56;
    m.surface=enamel;
    auto radial=[n](int i) {
        const float a=6.2831853f*i/n;
        return glm::vec2(std::cos(a),std::sin(a));
    };
    for (int i=0;i<n;++i) {
        const auto a=radial(i),b=radial(i+1);
        m.polygon(f,{a*5.294f,a*5.664f,b*5.664f,b*5.294f},.062f);
    }
    for (float x:{-1.4f,1.4f}) m.face(f,{{x-.3f,-2.2f},{x+.3f,2.2f}},.062f);
    m.face(f,{{-1.1f,-.3f},{1.1f,.3f}},.062f);
    if (lod) return;
    for (int i=0;i<16;++i) {
        const float a=i*.39269908f;
        const glm::vec3 out(std::sin(a),0,std::cos(a)),right(std::cos(a),0,-std::sin(a));
        const Frame marker{f.origin+out*5.821f,right,-out,f.out};
        m.surface=iron;
        m.block(marker,{{-.134f,-.089f},{.134f,.089f}},.021f,.078f);
        m.surface={Material::Lamp,{.057f,1.07f,.393f}};
        m.block(marker,{{-.089f,-.067f},{.089f,.067f}},.074f,.112f);
        if (i%4) continue;
        m.surface=gold;
        m.polygon(marker,{{-.424f,.757f},{.424f,.757f},{0,1.613f}},.062f);
    }
}

inline void aerial(MeshBuilder& m,glm::vec3 base,int lod) {
    m.surface=zinc;
    m.cylinder(base,.12f,14.f,8);
    m.surface=beacon;
    m.box(base+glm::vec3(0,14.119f,0),{.147f,.129f,.147f});
    if (lod>=2) return;
    m.surface=iron;
    m.box(base+glm::vec3(0,.307f,0),{.294f,.319f,.294f},kNoBottom);
    for (float y:{6.f,10.f,13.f}) {
        m.surface=red;
        m.box(base+glm::vec3(0,y,0),{.664f,.047f,.057f});
        m.surface=enamel;
        for (float x:{-.621f,.621f})
            m.box(base+glm::vec3(x,y+.06f,0),{.087f,.594f,.079f});
    }
    if (lod) return;
    // The transmitter dish looks slightly above the horizon. Keep the
    // horn and supports in the corner behind the pad perimeter.
    const Frame f{base+glm::vec3(0,3.717f,.244f),{1,0,0},{0,.94f,-.34117f},{0,.34117f,.94f}};
    const auto ring=[&](int i) {
        const float a=i*6.2831853f/16.f;
        return glm::vec2(std::cos(a),std::sin(a));
    };
    m.surface=iron;
    m.box(base+glm::vec3(0,3.699f,.151f),{.143f,.125f,.157f});
    const auto point=[&](glm::vec2 d,float r) { return f.at(d.x*r,d.y*r,.467f*r*r); };
    for (int i=0;i<16;++i) {
        const auto a=ring(i),b=ring(i+1);
        const auto p=point(a,.384f),q=point(b,.384f),u=point(a,.73f),v=point(b,.73f);
        m.surface=enamel;
        m.tri(f.origin,p,q,{0,0},a*.384f,b*.384f);
        m.quad(p,u,v,q,a*.384f,a*.73f,b*.73f,b*.384f);
        m.surface=zinc;
        m.quad(q,v,u,p,b*.384f,b*.73f,a*.73f,a*.384f);
        m.tri(f.origin,q,p,{0,0},b*.384f,a*.384f);
        if (i%4) continue;
        m.surface=iron;
        m.beam(u,f.at(0,0,.679f),f.right*.022f,f.up*.022f);
    }
    m.surface=iron;
    m.block(f,{{-.085f,-.074f},{.085f,.074f}},.61f,.751f,kAllFaces);
    m.surface=red;
    for (float y:{1.32f,2.47f,5.74f,8.314f,11.917f})
        m.cylinder(base+glm::vec3(0,y,0),.133f,.419f,8);
}

inline void stairHouse(MeshBuilder& m,glm::vec3 hut,int lod) {
    m.surface={Material::Brick,{.62f,.36f,.3f}};
    m.box(hut+glm::vec3(0,1.35f,0),{1.3f,1.35f,1.3f},kNoBottom);
    m.surface=enamel;
    m.box(hut+glm::vec3(0,2.75f,0),{1.45f,.08f,1.45f});
    const Frame f{hut+glm::vec3(0,0,1.3f)};
    m.surface=iron;
    m.block(f,{{-.542f,.008f},{.542f,2.16f}},-.012f,.056f);
    if (lod>=2) return;
    m.surface=navy;
    m.block(f,{{-.481f,.021f},{.481f,2.097f}},.046f,.092f);
    m.surface=red;
    m.block(f,{{-.82f,2.258f},{.82f,2.617f}},-.013f,.152f);
    m.surface=lamp;
    lettering::text(m,f,0,2.429f,.163f,"STUDIO",.239f,false);
    if (lod) return;
    m.surface=zinc;
    m.block(f,{{-.42f,.953f},{.42f,1.042f}},.081f,.192f);
    m.block(f,{{-.457f,.049f},{.457f,.228f}},.085f,.127f);
    m.surface=iron;
    m.block(f,{{-.78f,2.192f},{.78f,2.237f}},-.026f,.356f);
    m.surface=lamp;
    m.quad(f.at(0,2.178f,.244f),f.right*.421f,f.out*.067f);
    const Frame side{hut+glm::vec3(-1.3f,0,0),{0,0,1},{0,1,0},{-1,0,0}};
    m.surface=iron;
    m.block(side,{{-.62f,1.097f},{.62f,2.076f}},-.016f,.065f);
    m.surface=zinc;
    for (int i=0;i<8;++i) {
        const float y=1.145f+i*.11f;
        m.block(side,{{-.578f,y},{.578f,y+.061f}},.056f,.124f,kFront|kTop|kBottom);
    }
}

} // namespace gen::facility
