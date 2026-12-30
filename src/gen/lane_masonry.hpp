#pragma once

#include "gen/parcel_windows.hpp"
#include "gen/service_letters.hpp"
#include "gen/building.hpp"

namespace gen::parcel::alley {

// Splayed voussoirs over a flat-headed stockroom window. The colour and
// count change with the address, but the centre stone and clear opening
// always follow the actual window used for both the shell and the room.
inline void jackArch(MeshBuilder& m,const Frame& f,Rect pane,std::uint64_t key) {
    constexpr glm::vec3 colours[]={{.712f,.612f,.439f},{.80f,.744f,.638f},
        {.647f,.324f,.202f},{.801f,.491f,.315f},{.751f,.622f,.422f}};
    const auto block=colours[key%std::size(colours)];
    const float x=pane.centre().x,h=pane.max.y;
    const float half=.5f*pane.w()+.044f,tall=.212f;
    const int count=pane.w()>1.51f ? 13 : 11;
    m.surface={Material::Concrete,{.273f,.263f,.226f}};
    m.block(f,{{x-half-.087f,h},{x+half+.087f,h+tall}},0,.015f,kNoBack);
    const auto slab=[&](glm::vec2 a,glm::vec2 b,glm::vec2 c,glm::vec2 d,float z) {
        const auto point=[&](glm::vec2 q) { return f.at(x+q.x,h+q.y,z); };
        m.quad(point(a),point(b),point(c),point(d),a,b,c,d);
    };
    for (int i=0;i<count;++i) {
        const bool centre=i==count/2;
        const float u=2.f*i/count-1.f,v=2.f*(i+1)/count-1.f;
        const float top=centre ? tall+.035f : tall;
        const float tone=.863f+.036f*((key>>((i*3)%48))&7u);
        m.surface={Material::Concrete,centre ? glm::vec3(.919f,.815f,.657f) : block*tone};
        slab({half*u+.006f,.003f},{half*v-.006f,.003f},
             {(half+.084f)*v-.006f,top},{(half+.084f)*u+.006f,top},centre ? .047f : .024f);
    }

    // Only the lip projects beyond the brickwork. Even the narrowest
    // pair leaves more than a metre between the opposing sill edges.
    const float y=pane.min.y;
    m.surface={Material::Concrete,{.388f,.361f,.308f}};
    m.block(f,{{x-half,y-.115f},{x+half,y-.042f}},0,.017f,kFront|kLeft|kRight);
    m.surface={Material::Concrete,{.742f,.693f,.563f}};
    m.block(f,{{x-half-.054f,y-.078f},{x+half+.054f,y}},0,.028f,kNoBack);
}

// A small enamel nameplate identifies the turn from either end. The
// street house supplies a single name shared by both returns.
inline void yardName(MeshBuilder& m,const Frame& f,float x,std::uint64_t key) {
    constexpr std::string_view names[]{"ROSE YARD","BELL CT","WREN CT","SALT YARD","BOW MEWS","DEAN YARD",
                                       "KING CT","MALT YARD","SWAN CT","DOVE MEWS","PORT CT","CHAPEL CT"};
    constexpr Surface white{Material::TrimPaint,{.941f,.922f,.856f}};
    constexpr Surface black{Material::TrimPaint,{.072f,.104f,.151f}};
    const auto name=names[key%std::size(names)];
    const float half=.069f*name.size()+.089f;
    m.surface=black;
    m.block(f,{{x-half,2.978f},{x+half,3.319f}},0,.038f,kNoBack);
    m.surface=white;
    m.face(f,{{x-half+.021f,2.999f},{x+half-.021f,3.298f}},.044f);
    m.surface=black;
    lettering::text(m,f,x,3.147f,.051f,name,.189f,false);
    for (float end:{x-half+.061f,x+half-.061f}) m.face(f,{{end-.012f,3.135f},{end+.012f,3.159f}},.052f);
}

inline void masonry(MeshBuilder& m,const Wall& wall,const OfficeParams& p,int face) {
    const auto& [f,w]=wall;
    const auto& s=p.facade;
    const auto pane=servicePane(p.outline);
    const float c=std::min(w*.25f,s.corner);
    const auto bays=repeatAlong(w-2.f*c,s.bay);
    const auto key=rng::hash(p.seed,0xF257);
    for (int i=0;i<bays.count;++i) {
        const Rect cell{{c+i*bays.step,0},{c+(i+1)*bays.step,s.groundHeight}};
        jackArch(m,f,openingIn(cell,pane),key);
    }
    if ((face==3 || face==4) && p.outline.shape==town::Profile::StreetWing)
        yardName(m,f,w*(face==3 ? .24f : .76f),key);
}

} // namespace gen::parcel::alley
