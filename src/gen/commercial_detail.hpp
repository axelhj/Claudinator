#pragma once

#include "gen/exterior_detail.hpp"
#include "gen/parcel_geometry.hpp"

#include <algorithm>
#include <cmath>

namespace gen::commercial {

inline constexpr Surface darkMetal{Material::Aluminum,{.125f,.151f,.17f}};
inline constexpr Surface brass{Material::Aluminum,{.64f,.45f,.234f}};

inline Surface dressStone(const FacadeSpec& s) {
    constexpr glm::vec3 sandstone[]{{.94f,.845f,.68f},{.715f,.636f,.532f},{.855f,.812f,.704f},{.638f,.511f,.38f}};
    return {Material::Concrete,sandstone[rng::hash(s.seed,0xC0BE)%4]};
}

// The blocks follow the eight facets of the arched opening. Keep the
// inner edge clear so a broken pane still exposes the room behind it.
inline void arch(MeshBuilder& m, const Frame& f, Rect opening, Surface trim) {
    const float r = opening.w()*.5f;
    const auto centre = glm::vec2{opening.centre().x,opening.max.y-r};
    for (int i=0; i<8; ++i) {
        const auto axis = [](int k) {
            const float a = .392699082f*k;
            return glm::vec2(std::cos(a),std::sin(a));
        };
        const auto d = axis(i), e = axis(i+1);
        const auto a = centre + d*r, b = centre + d*(r+.138f);
        const auto c = centre + e*(r+.138f), u = centre + e*r;
        m.surface = {trim.material,trim.tint*(i%2 ? .901f : 1.f)};
        m.quad(f.at(a.x,a.y,.081f),f.at(b.x,b.y,.081f),f.at(c.x,c.y,.081f),f.at(u.x,u.y,.081f),a,b,c,u);
        m.quad(f.at(a.x,a.y,.081f),f.at(u.x,u.y,.081f),f.at(u.x,u.y),f.at(a.x,a.y),
               {0,0},{.3927f*r,0},{.3927f*r,.081f},{0,.081f});
    }
    const float x = opening.centre().x, top = opening.max.y;
    m.surface = trim;
    m.block(f,{{x-.091f,top+.011f},{x+.091f,top+.198f}},.039f,.129f);
}

inline void loftFront(MeshBuilder& m, const OfficeParams& p, int lod) {
    if (lod>=2) return;
    const auto& s = p.facade;
    const auto walls = parcel::walls(p.box,p.outline,0);
    const auto& [f,w] = walls[p.front];
    const auto stone = dressStone(s);
    const auto style = rng::hash(p.seed,0x519E)%3;
    const float top = facadeHeight(s), base = s.groundHeight;
    const float corner = std::min(s.corner,w*.25f);
    const auto bays = repeatAlong(w-2*corner,s.bay);
    const Surface piers = s.frenchBalconies || style == 0 ? stone : Surface{s.wall.material,s.wall.tint*1.17f};
    // A projecting cornice, with a shadow reveal under the leading edge.
    // The thin profile leaves the heads of the top-storey windows clear.
    m.surface = stone;
    if (p.outline.angular()) {
        const auto r=p.outline.ring(p.box.min,p.box.max);
        parcel::belt(m,parcel::inset(r,-.273f),parcel::inset(r,.025f),top-.179f,top+.066f);
    } else m.trimBand(p.box.min,p.box.max,top-.179f,top+.066f,.32f);
    m.surface = {stone.material,stone.tint*.65f};
    m.block(f,{{-.122f,top+.066f},{w+.122f,top+.182f}},0,.205f,lod ? kFront : kNoBack);
    m.surface = stone;
    m.block(f,{{0,base-.137f},{w,base+.029f}},0,.187f,lod ? kFront : kNoBack);
    if (!lod) {
        const auto teeth = repeatAlong(w,style == 1 ? .57f : .91f);
        // Keep the brackets on the frieze, above the windows.
        for (int i=0;i<teeth.count;++i) {
            const float x = teeth.centre(i), radius = style == 1 ? .092f : .16f;
            m.block(f,{{x-radius,top+.075f},{x+radius,top+.222f}},0,.291f,kFront|kLeft|kRight|kBottom);
        }
        m.block(f,{{-.1f,top+.222f},{w+.1f,top+.31f}},0,.342f);
    }
    const auto upright = [&](float x,float half) {
        if (half < .029f) return;
        m.surface = piers;
        m.block(f,{{x-half,base+.029f},{x+half,top-.179f}},0,.121f,lod ? kFront : kFront|kLeft|kRight);
        if (lod) return;
        m.surface = stone;
        for (float y : {base+.029f,top-.401f})
            m.block(f,{{x-half-.036f,y},{x+half+.036f,y+.222f}},0,.162f);
    };
    upright(corner*.45f,corner*.38f);
    upright(w-corner*.45f,corner*.38f);

    if (!s.frenchBalconies && !s.a.shutters && !s.b.shutters && !s.top.shutters) {
        const float maxWindow = std::min(bays.step-.3f,std::max({s.a.width,s.b.width,s.topOwn ? s.top.width : 0.f}));
        const float half = std::clamp((bays.step-maxWindow)*.5f-.168f,0.f,.168f);
        const int interval = style == 2 ? 3 : 2;
        for (int i=1;i<bays.count;++i)
            if (std::min(i,bays.count-i)%interval==0) upright(corner+bays.step*i,half);
    }
    if (lod) return;
    for (int level=0;level<std::min({s.floors,s.detailFloors,3});++level) {
        const float y = level ? base+(level-1)*s.floorHeight : 0;
        for (int i=0;i<bays.count;++i) {
            const auto& pane=windowAt(s,level,i,bays.count,true);
            if (pane.door || !pane.arch) continue;
            const float x = corner+i*bays.step;
            const auto o = openingIn({{x,y},{x+bays.step,y+(level ? s.floorHeight : base)}},pane);
            arch(m,f,o,stone);
        }
    }
}

inline void canopy(MeshBuilder& m, const Wall& wall, const FacadeSpec& s, int lod) {
    if (lod>=2) return;
    const auto& [f,w] = wall;
    const float y = std::min(s.groundHeight-.5f,3.4f);
    const float half = std::min(3.f,w*.25f);
    const float x = std::clamp(entrance(wall,s).centre().x,half,w-half);
    const bool warm = rng::hash(s.seed,0xC29B)%3!=0;
    const Surface alloy = warm ? brass : Surface{Material::Aluminum,{.51f,.568f,.596f}};
    m.surface = darkMetal;
    m.block(f,{{x-half,y},{x+half,y+.229f}},0,2.2f);
    if (lod) return;
    m.surface = alloy;
    m.block(f,{{x-half-.025f,y+.112f},{x+half+.025f,y+.182f}},.012f,2.235f,kFront|kRight|kLeft);
    // Warm slatted undersides are visible from the street on approach.
    m.surface = warm ? Surface{Material::TrimPaint,{.43f,.25f,.148f}} : alloy;
    const auto slats = repeatAlong(half*2-.25f,.31f);
    for (int i=0; i<slats.count; ++i) {
        const float u = x-half+.125f+i*slats.step;
        m.block(f,{{u+.009f,y-.041f},{u+slats.step-.009f,y}},.012f,2.094f,kFront|kBottom);
    }
    for (float side : {-1.f,1.f}) {
        const float u = x+side*(half-.34f);
        m.surface = alloy;
        const float high = std::min(y+1.37f, s.groundHeight-.107f);
        m.beam(f.at(u-.029f,y+.218f,1.96f), f.at(u-.029f,high,0), f.right*.058f, f.up*.061f);
        m.block(f,{{u-.103f,high-.087f},{u+.103f,high+.1f}},0,.116f);
        m.surface = {Material::Lamp,{1.f,.863f,.643f}};
        m.block(f,{{u-.065f,y-.061f},{u+.065f,y-.038f}},.19f,1.957f,kFront|kBottom|kLeft|kRight);
    }
}

} // namespace gen::commercial
