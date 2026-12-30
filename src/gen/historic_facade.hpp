#pragma once

#include "gen/building.hpp"
#include "gen/building_condition.hpp"
#include "gen/service_letters.hpp"
#include "gen/exterior_detail.hpp"

#include <algorithm>
#include <cmath>

namespace gen::stone::historic {

enum class Finish { Ashlar, Limewash, Brick };

inline Finish finish(const OfficeParams& p) {
    const auto mix=rng::hash(p.seed,0xFA7A)%10;
    if (p.stone==StoneHouse::Brownstone)
        return mix<3 ? Finish::Brick : mix<5 ? Finish::Limewash : Finish::Ashlar;
    return mix<4 ? Finish::Limewash : Finish::Ashlar;
}

// Keep the existing street-wide choice of light or russet stone. Nearby
// houses have their own painted joinery and sometimes a rendered upper wall.
// Neither the floor, bay, door nor the window opening changes.
inline void decorate(OfficeParams& p) {
    auto& f=p.facade;
    const bool russet=p.stone==StoneHouse::Brownstone;
    Rng r(rng::hash(p.seed,0xFAC07));
    constexpr glm::vec3 buff[]={{.965f,.881f,.709f},{.937f,.844f,.738f},{.867f,.828f,.783f},{.93f,.77f,.64f}};
    constexpr glm::vec3 red[]={{.672f,.387f,.26f},{.77f,.456f,.295f},{.586f,.319f,.237f},{.725f,.528f,.364f}};
    constexpr glm::vec3 stucco[]={{.925f,.692f,.505f},{.98f,.865f,.701f},{.697f,.78f,.672f},
                                  {.738f,.796f,.827f},{1.04f,.837f,.472f},{.925f,.641f,.54f}};
    constexpr glm::vec3 ochre[]={{.895f,.535f,.322f},{.868f,.46f,.33f},{.908f,.689f,.491f}};
    constexpr glm::vec3 brick[]={{.927f,.807f,.705f},{.825f,.87f,.775f},{.786f,.636f,.535f}};
    constexpr glm::vec3 wood[]={{.061f,.147f,.114f},{.108f,.219f,.21f},{.064f,.106f,.17f},
        {.252f,.063f,.056f},{.245f,.29f,.184f},{.153f,.232f,.316f},{.228f,.119f,.058f}};
    const auto masonry=(russet ? r.pick(red) : r.pick(buff))*r.uniform(.95f,1.04f);
    const auto lime=glm::mix(masonry,r.pick(buff),russet ? .58f : .25f);
    const auto trim=Surface{Material::Concrete,lime*r.uniform(1.09f,1.16f)};
    f.groundWall={Material::Concrete,glm::mix(masonry,lime,.31f)*r.uniform(.761f,.892f)};
    switch (finish(p)) {
        case Finish::Brick: f.wall={Material::Brick,r.pick(brick)}; break;
        case Finish::Limewash: f.wall={Material::Concrete,russet ? r.pick(ochre) : r.pick(stucco)}; break;
        case Finish::Ashlar: f.wall={Material::Concrete,masonry}; break;
    }
    const auto paint=r.pick(wood);
    const auto frame=r.chance(.71f) ? glm::vec3(.895f,.856f,.769f) : paint;
    f.doorSpec.frameSurface={Material::TrimPaint,paint};
    f.windowGardens=false; // Historic sills and planters are fitted together.
    const bool shutters=r.chance(russet ? .105f : .259f);
    for (auto* pane : {&f.a,&f.b,&f.top,&f.ground}) {
        pane->frameSurface={Material::TrimPaint,frame};
        pane->trimSurface=trim;
        pane->shutterTint=paint;
        pane->shutters=shutters && pane!=&f.ground;
        if (pane==&f.top) {
            pane->cols=2;
            pane->rows=russet ? 1 : 2;
        }
    }
}

inline void masonry(std::vector<Vertex>& vertices,std::size_t start,const OfficeParams& p) {
    const auto condition=buildingCondition(BuildingType::Loft,p.seed);
    const unsigned clean=p.historic ? 24u+unsigned(p.seed%39u) : 0u;
    const unsigned wear=condition==Condition::Maintained ? clean : condition==Condition::Worn ? 145u : 246u;
    const bool plaster=p.historic && finish(p)==Finish::Limewash;
    for (auto k=start;k<vertices.size();++k) {
        auto& v=vertices[k];
        if (v.material!=unsigned(Material::Concrete) || v.windowId || std::abs(v.normal.y)>=.1f) continue;
        // Limewash has fine mottling but lacks the large dressed stone joints
        // of the plinth. Only opaque wall triangles carry this weather code.
        const bool plain=plaster && v.color==p.facade.wall.tint;
        v.windowId=(plain ? 0x59000000u : 0x5A000000u) | unsigned(p.seed&0x7fff00) | wear;
    }
}

inline constexpr Surface brass{Material::Aluminum,{.792f,.521f,.193f}};
inline constexpr Surface castIron{Material::Aluminum,{.101f,.116f,.13f}};

inline void lintel(MeshBuilder& m,const Frame& f,Rect o,const FacadeSpec& facade,
                   int level,int i,int count,int lod) {
    const auto stone=facade.a.trimSurface;
    const float top=o.max.y,x=o.centre().x,half=o.w()*.5f+.18f;
    m.surface=stone;
    if (lod) {
        m.face(f,{{x-half,top},{x+half,top+.149f}},.082f);
        return;
    }
    m.block(f,{{x-half+.04f,top},{x+half-.04f,top+.128f}},0,.117f,kNoBack);
    const unsigned variant=unsigned(rng::hash(facade.seed,0x71E)%5u);
    const bool centre=i==count/2 || i==(count-1)/2;
    const bool pediment=level==1 && (variant==1 || (variant>=2 && centre));
    if (level!=1 && !(!level && centre)) return;
    m.block(f,{{x-half,top+.128f},{x+half,top+.187f}},.006f,.21f);
    if (!pediment) return;
    const float base=top+.187f;
    m.surface.tint*=.8f;
    m.tri(f.at(x-half,base,.061f),f.at(x+half,base,.061f),f.at(x,base+.176f,.061f),
          {0,0},{half*2.f,0},{half,.176f});
    m.surface=stone;
    for (float sign:{-1.f,1.f})
        m.beam(f.at(x+sign*half,base,.003f),f.at(x,base+.176f,.003f),f.up*.054f,f.out*.174f);
    if (variant==4) {
        m.surface=brass;
        m.quad(f.at(x,base+.069f,.074f),f.right*.059f+f.up*.038f,f.up*.038f-f.right*.059f);
    }
}

// A shallow painted pane on an upper end or courtyard wall still needs
// the same large divisions as a sash seen on the return around the corner.
inline void mullions(MeshBuilder& m,const Frame& f,Rect o,const WindowSpec& w,bool cross) {
    m.surface=w.frameSurface;
    const float x=o.centre().x;
    m.face(f,{{x-.026f,o.min.y},{x+.026f,o.max.y}},.052f);
    if (!cross) return;
    const float y=w.arch ? o.max.y-o.w()*.5f : o.centre().y;
    m.face(f,{{o.min.x,y-.026f},{o.max.x,y+.026f}},.056f);
}

inline void courtyard(MeshBuilder& m,const Wall& wall,const FacadeSpec& s) {
    const auto& [f,width]=wall;
    const auto bays=repeatAlong(width-2.f*s.corner,s.bay);
    for (int level=0;level<s.floors;++level) {
        const float y=level ? s.groundHeight+(level-1)*s.floorHeight : 0;
        for (int i=0;i<bays.count;++i) {
            const auto& w=windowAt(s,level,i,bays.count,false);
            const float x=s.corner+i*bays.step;
            const auto o=openingIn({{x,y},{x+bays.step,y+(level ? s.floorHeight : s.groundHeight)}},w);
            mullions(m,f,o,w,true);
            m.surface=w.trimSurface;
            m.face(f,{{o.min.x-.13f,o.min.y-.091f},{o.max.x+.13f,o.min.y}},.092f);
        }
    }
}

inline void sill(MeshBuilder& m,const Frame& f,Rect o,const WindowSpec& w,int level,int lod) {
    const float base=o.min.y,x=o.centre().x,half=.5f*o.w()+.128f;
    m.surface=w.trimSurface;
    if (lod) {
        m.face(f,{{x-half,base-.112f},{x+half,base}},.101f);
        // Keep the principal mullion as the deep window frame drops away.
        mullions(m,f,o,w,false);
        return;
    }
    m.block(f,{{x-half,base-.082f},{x+half,base}},-w.depth,.185f);
    if (level<2) {
        m.surface.tint*=.833f;
        m.block(f,{{x-half+.065f,base-.144f},{x+half-.065f,base-.082f}},0,.118f,kNoBack&~kTop);
    }
    if (w.arch || w.shutters || level>2) return;
    m.surface=w.trimSurface;
    m.surface.tint*=.936f;
    for (float side : {-1.f,1.f}) {
        const float u=x+side*(half-.081f);
        m.block(f,{{u-.047f,base},{u+.047f,o.max.y}},0,.068f,kFront|(side<0 ? kRight : kLeft));
    }
}

inline void doorFurniture(MeshBuilder& m,const Frame& f,Rect door,const FacadeSpec& facade) {
    const float x=door.centre().x;
    const float r=door.w()*.5f,cy=door.max.y-r;
    // Keep the radial glazing bars in the fixed fanlight above the door.
    m.surface=facade.doorSpec.frameSurface;
    for (int i : {1,2,4,5}) {
        const float angle=i*.523598776f;
        const auto axis=std::cos(angle)*f.right+std::sin(angle)*f.up;
        const auto normal=std::cos(angle)*f.up-std::sin(angle)*f.right;
        m.quad(f.at(x,cy,.084f-facade.doorSpec.depth)+axis*(.5f*r),axis*(r*.44f),normal*.013f);
    }
    // A vitreous enamel number and a brass bell panel share one jamb.
    const float u=x+r+.107f;
    m.surface={Material::TrimPaint,{.891f,.836f,.717f}};
    m.block(f,{{u-.112f,1.641f},{u+.112f,1.806f}},.19f,.226f);
    m.surface={Material::TrimPaint,{.033f,.093f,.165f}};
    m.face(f,{{u-.103f,1.65f},{u+.103f,1.797f}},.23f);
    m.surface={Material::TrimPaint,{.973f,.913f,.81f}};
    const int n=10+int(rng::hash(facade.seed,0xB311)%90u);
    const char number[]{char('0'+n/10),char('0'+n%10)};
    lettering::text(m,f,u,1.724f,.235f,{number,2},.108f,false);
    m.surface=brass;
    m.block(f,{{u-.07f,1.112f},{u+.07f,1.429f}},.202f,.232f);
    for (int i=0;i<3;++i) {
        const float y=1.168f+.101f*i;
        m.surface=castIron;
        m.face(f,{{u-.058f,y-.013f},{u+.058f,y+.031f}},.237f);
        m.surface={Material::TrimPaint,{.893f,.831f,.738f}};
        m.face(f,{{u-.043f,y-.003f},{u+.043f,y+.021f}},.242f);
        m.surface=brass;
        m.block(f,{{u-.014f,y-.052f},{u+.014f,y-.022f}},.232f,.262f);
    }
}

// Dressed quoins return around an exposed end. Against a shared wall the
// same material thins to a pilaster rather than joining the next window.
inline void piers(MeshBuilder& m,const OfficeParams& p,const Wall& wall,int lod) {
    const auto& [f,w]=wall;
    const auto& s=p.facade;
    const auto h=facadeHeight(s);
    const bool corners=finish(p)!=Finish::Ashlar || (p.seed&8u);
    m.surface=s.a.trimSurface;
    for (bool right:{false,true}) {
        const float start=right ? w-.355f : .0f;
        const bool exposed=!(p.partyWalls & (1u<<(right?1:3)));
        if (!corners && !exposed) continue;
        if (!lod && exposed) {
            for (int i=0;i*.53f<h-.7f;++i) {
                const float y=i*.53f,depth=i%2 ? .27f : .435f;
                const float x=right ? w-depth : 0;
                m.surface.tint=s.a.trimSurface.tint*(i%3 ? .973f : 1.f);
                m.block(f,{{x,y},{x+depth,y+.51f}},0,.083f,kFront|(right ? kLeft : kRight)|kBottom);
            }
        } else {
            m.surface.tint=s.a.trimSurface.tint*.931f;
            m.block(f,{{start,0},{start+.355f,h-.185f}},0,.064f,kFront|(right ? kLeft : kRight));
        }
    }
    const auto opening=repeatAlong(w-2.f*s.corner,s.bay);
    const float door=s.corner+opening.centre(opening.count/2);
    for (bool right:{false,true}) {
        const float a=right ? door+.5f*s.doorSpec.width+.221f : 0.f;
        const float b=right ? w : door-.5f*s.doorSpec.width-.221f;
        if (b-a<.08f) continue;
        m.surface={Material::Concrete,s.groundWall.tint*.695f};
        m.block(f,{{a,0},{b,.219f}},0,.115f,kFront|kTop|kLeft|kRight);
        if (!lod) {
            m.surface=s.a.trimSurface;
            m.block(f,{{a,.219f},{b,.281f}},0,.144f,kNoBack&~kBottom);
        }
    }
    if (lod || s.floors<4) return;
    const float y=s.groundHeight+(s.floors-2)*s.floorHeight;
    m.surface=s.a.trimSurface;
    m.block(f,{{0,y-.105f},{w,y+.006f}},0,.129f,kFront|kBottom|kTop);
    m.surface.tint*=.81f;
    m.block(f,{{0,y-.172f},{w,y-.105f}},0,.074f,kFront|kBottom);
}

} // namespace gen::stone::historic
