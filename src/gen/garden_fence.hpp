#pragma once

#include "gen/garden.hpp"
#include "gen/hedge.hpp"

namespace gen::garden {

inline void coping(MeshBuilder& m,const FencePanel& strip,float half,glm::vec3 color,int lod) {
    auto a=strip.a,b=strip.b;
    auto d=glm::normalize(glm::vec3(b.x-a.x,0.f,b.z-a.z));
    const auto out=glm::vec3(-d.z,0.f,d.x);
    a-=d*.073f;
    b+=d*.073f;
    m.surface={Material::Kerb,color};
    const auto low=out*half+glm::vec3{0,.156f,0};
    m.beam(a-low,b-low,out*(2.f*half),{0,.233f,0});
    if (lod) return;
    m.surface={Material::Concrete,color*1.14f};
    const auto top=glm::vec3(0,.071f,0)-out*(half+.037f);
    m.beam(a+top,b+top,out*(2.f*half+.074f),{0,.062f,0});
    m.surface={Material::DirtTrack,{.276f,.195f,.097f}};
    const auto soil=glm::vec3(0,.141f,0)-out*(half-.06f);
    m.quad(a+soil,a+soil+out*(2.f*half-.12f),b+soil+out*(2.f*half-.12f),b+soil,
           {0,0},{0,1},{1,1},{1,0});
}

inline void furniture(MeshBuilder& m,const Placement& p,const Court& court,const GroundFn& ground,
                      int lod,std::vector<FencePanel>* panels,const fire::Cell* damage) {
    if (lod>=2) return;
    Rng rng(court.seed);
    const auto iron=rng.chance(p.apartments ? .72f : .91f);
    const auto pale=rng.chance(.44f);
    const auto stone=pale ? glm::vec3(.717f,.637f,.493f) : glm::vec3(.374f,.407f,.405f);
    const auto railColor=iron ? glm::vec3(.089f,.123f,.114f) :
                        pale ? glm::vec3(.443f,.235f,.122f) : glm::vec3(.914f,.839f,.677f);
    const auto palette=rng.next();
    const auto here=[&](float x,float z) { return p.centre+p.walk.right()*x+p.forward*z; };
    const auto plantGround=[&](glm::vec2 at){ return ground(at)+.096f; };
    const auto previous=m.surface;
    const auto room=std::min(court.z-p.footprint.max.y-.15f,p.walk.gate.y-court.z-.59f);
    court.each([&](Bed bed) {
        FenceSpec leaves{FenceStyle::Hedge};
        leaves.seed=palette;
        for (int i=1;i<=12 && hedges::form(leaves.seed).width>2.f*room;++i)
            leaves.seed=rng::hash(palette,i);
        const auto half=hedges::form(leaves.seed).width*.5f;
        const auto a=here(bed.left,court.z),b=here(bed.right,court.z);
        leaves.color=glm::vec3(rng.uniform(.85f,1.08f));
        leaves.height=rng.uniform(.56f,.91f);
        const auto endpoint=[&](glm::vec2 q){ return glm::vec3{q.x,ground(q)+.043f,q.y}; };
        if (!panels) coping(m,{endpoint(a),endpoint(b)},half+.075f,stone,lod);
        fenceRun(m,{a,b},leaves,plantGround,lod,panels,damage);

        // A low railing is a separate breakable panel. Foliage retains
        // the yielding, independently burnable behaviour of a street hedge.
        const auto z=court.z+half+.191f;
        FenceSpec rail{iron ? FenceStyle::Iron : FenceStyle::Picket};
        rail.seed=rng.next();
        rail.height=iron ? .663f : .71f;
        rail.color=railColor;
        fenceRun(m,{here(bed.left-.1f,z),here(bed.right+.1f,z)},rail,ground,lod,panels,damage);
    });
    m.surface=previous;
}

} // namespace gen::garden
