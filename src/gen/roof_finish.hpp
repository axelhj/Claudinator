#pragma once

#include "gen/roof_plan.hpp"

namespace gen::rooftop {

inline Surface covering(const OfficeParams& p) {
    constexpr Surface covers[]{
        {Material::Concrete,{.402f,.432f,.448f}}, {Material::Concrete,{.691f,.654f,.594f}},
        {Material::Concrete,{.554f,.529f,.492f}}, {Material::Concrete,{.856f,.849f,.833f}},
        {Material::Concrete,{.579f,.573f,.563f}}, {Material::Concrete,{.447f,.469f,.493f}}};
    return p.facade.frenchBalconies ? Surface{Material::FloorTile,{.854f,.633f,.471f}}
                                    : covers[rng::hash(p.seed,0x71CD)%6];
}

// The distant roof still costs one quad. Keep the stair side in the UV
// orientation. Sizes are in half metres, with four possible stair insets.
// The remaining bits name the two groups of actual fixtures on the deck.
inline std::uint32_t deckPattern(const OfficeParams& p,Footprint box,Footprint stairs) {
    const auto size=box.size();
    if (size.x>63.5f || size.y>63.5f) return 0;
    const auto metre=[](float x){ return unsigned(std::round(x*2.f)); };
    unsigned layoutBits=0;
    layout(box,stairs,0.f,p.seed,p.waterTank,p.facade.frenchBalconies,[&](Fixture kind,LocalBox b) {
        switch (kind) {
        case Fixture::Tank: layoutBits|=2; break;
        case Fixture::AirHandler: layoutBits|=b.min.z<box.min.y+2.f ? 12 : 1; break;
        case Fixture::FlowerBed: layoutBits|=4; break;
        case Fixture::Collector: layoutBits|=8; break;
        case Fixture::Shade: layoutBits|=3; break;
        case Fixture::ShadePost: break;
        }
    });
    const auto inset=std::min(stairs.min.x-box.min.x,box.max.x-stairs.max.x);
    const auto side=unsigned(std::clamp(std::round((inset-.75f)/.37f),0.f,3.f));
    const auto end=std::min(15u,metre(std::max(0.f,stairs.max.y-box.min.y-6.f)));
    return 0x6C000000u | (metre(size.x)<<17) | (metre(size.y)<<10) | (side<<8) | (end<<4) | layoutBits;
}

inline void distantDeck(MeshBuilder& m,const OfficeParams& p,Footprint box,Footprint stairs,float h) {
    const auto saved=m.windowId;
    m.windowId=deckPattern(p,box,stairs);
    m.surface=covering(p);
    const auto a=box.min,b=box.max;
    const bool right=stairs.centre().x>box.centre().x;
    const float l=right ? b.x-a.x : 0.f, r=right ? 0.f : b.x-a.x;
    m.quad({a.x,h,b.y},{b.x,h,b.y},{b.x,h,a.y},{a.x,h,a.y},
           {l,b.y-a.y},{r,b.y-a.y},{r,0},{l,0});
    m.windowId=saved;
}
}
