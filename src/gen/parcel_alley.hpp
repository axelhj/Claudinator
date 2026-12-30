#pragma once

#include <optional>

#include "damage.hpp"
#include "gen/entry_light.hpp"
#include "gen/lane_masonry.hpp"
#include "gen/parcel_geometry.hpp"
#include "gen/parcel_canvas.hpp"
#include "gen/parcel_bend.hpp"
#include "gen/parcel_ground.hpp"
#include "gen/parcel_windows.hpp"

namespace gen::parcel::alley {

inline constexpr Surface iron{Material::Aluminum,{.115f,.137f,.137f}};
inline constexpr Surface copper{Material::Aluminum,{.627f,.408f,.197f}};
inline constexpr Surface cement{Material::Concrete,{.58f,.566f,.535f}};
inline constexpr Surface enamel{Material::TrimPaint,{.115f,.202f,.183f}};
inline constexpr Surface lamp{Material::Lamp,{1.27f,.92f,.59f}};

// Cast collars and shoes bring the downpipe out from the cornice, then
// back to the wall, clear of the sill and window breaks on every storey.
inline void downpipe(MeshBuilder& m,const Frame& f,float x,const FacadeSpec& s,Surface finish,int lod) {
    const float top=facadeHeight(s);
    m.surface=finish;
    m.block(f,{{x-.065f,.21f},{x+.065f,top-.465f}},.082f,.212f,kFront|kLeft|kRight);
    if (lod) return;
    m.beam(f.at(x-.066f,.208f,.211f),f.at(x-.066f,.081f,.368f),f.right*.132f,f.up*.083f);
    m.block(f,{{x-.081f,.15f},{x+.081f,.375f}},.065f,.233f);
    m.beam(f.at(x-.065f,top-.55f,.082f),f.at(x-.065f,top-.27f,.233f),f.right*.13f,f.out*.13f);
    m.block(f,{{x-.166f,top-.353f},{x+.166f,top-.14f}},.04f,.371f);
    m.surface=iron;
    m.block(f,{{x-.192f,top-.19f},{x+.192f,top-.134f}},.023f,.393f);
    const auto clamp=[&](float y) {
        constexpr unsigned visible=kFront|kLeft|kRight;
        m.block(f,{{x-.126f,y-.067f},{x+.126f,y+.067f}},0,.088f,visible);
        m.block(f,{{x-.083f,y-.027f},{x+.083f,y+.027f}},.061f,.233f,visible);
    };
    clamp(.68f);
    clamp(2.437f);
    for (int n=1;n<s.floors;++n) clamp(s.groundHeight+(n-1)*s.floorHeight+.19f);
}

inline void meter(MeshBuilder& m,const Frame& f,float x,bool grille) {
    m.surface=iron;
    m.block(f,{{x-.367f,.226f},{x+.367f,.734f}},.0f,.084f);
    if (grille) {
        m.surface={Material::Aluminum,{.318f,.324f,.318f}};
        for (int i=0;i<6;++i) {
            const float y=.282f+i*.071f;
            m.beam(f.at(x-.313f,y,.116f),f.at(x+.313f,y,.116f),f.up*.038f,f.out*-.037f);
        }
        m.surface=cement;
        m.block(f,{{x-.415f,.73f},{x+.415f,.786f}},0,.149f);
        return;
    }
    m.surface={Material::Aluminum,{.457f,.479f,.464f}};
    m.block(f,{{x-.34f,.248f},{x+.34f,.718f}},.065f,.147f);
    m.surface=enamel;
    m.block(f,{{x-.265f,.412f},{x+.019f,.648f}},.137f,.183f);
    m.surface={Material::TrimPaint,{.72f,.675f,.539f}};
    m.face(f,{{x-.222f,.489f},{x-.024f,.609f}},.188f);
    m.surface=iron;
    for (float dx:{-.21f,.206f}) m.block(f,{{x+dx-.018f,.004f},{x+dx+.018f,.23f}},.026f,.069f);
    m.block(f,{{x+.223f,.404f},{x+.278f,.52f}},.12f,.187f);
    m.surface=copper;
    m.face(f,{{x+.134f,.562f},{x+.247f,.67f}},.155f);
}

inline void sconce(MeshBuilder& m,const Frame& f,float x,float y,int lod) {
    m.surface=iron;
    if (!lod) {
        m.block(f,{{x-.087f,y-.202f},{x+.087f,y+.18f}},.0f,.097f);
        m.block(f,{{x-.039f,y+.126f},{x+.039f,y+.194f}},.08f,.475f);
        m.beam(f.at(x-.021f,y-.156f,.068f),f.at(x-.021f,y+.117f,.402f),f.right*.042f,f.up*.055f);
    }
    m.block(f,{{x-.187f,y+.043f},{x+.187f,y+.129f}},.235f,.584f,kNoBack);
    const auto previous=m.windowId;
    m.windowId=kEntryLight;
    m.surface=lamp;
    m.block(f,{{x-.122f,y-.202f},{x+.122f,y+.048f}},.296f,.52f,kFront|kLeft|kRight|kBottom);
    m.windowId=previous;
    if (lod) return;
    m.surface=copper;
    m.block(f,{{x-.135f,y-.236f},{x+.135f,y-.194f}},.266f,.553f,kAllFaces);
    m.surface=iron;
    for (float u:{x-.12f,x+.12f}) for (float v:{.296f,.521f})
        m.block(f,{{u-.013f,y-.201f},{u+.013f,y+.047f}},v-.013f,v+.013f,kFront|kLeft|kRight|kBack);
}

// Four stockroom bays follow the curved masonry. Place service fittings
// only in the two wider end bays, leaving the central squeeze completely
// clear. The high bonding course continues across the inner corners.
inline void returnBay(MeshBuilder& m,const Wall& wall,const OfficeParams& p,int face,int lod) {
    const auto& [f,w]=wall;
    const auto& s=p.facade;
    const auto key=rng::hash(p.seed,0x451F,face);
    const float top=s.groundHeight;
    m.surface=cement;
    m.block(f,{{0,top-.24f},{w,top-.135f}},0,.088f,lod ? kFront : kNoBack);
    m.surface={Material::Brick,{.323f,.361f,.407f}};
    m.block(f,{{0,.004f},{w,.143f}},0,.023f,lod ? kFront : kNoBack);
    if (!lod) masonry(m,wall,p,face);
    if (face!=2 && face!=5) return;
    const auto x=face==2 ? .372f : w-.372f;
    if (face==2 || !(key%3)) downpipe(m,f,x,s,key%4 ? iron : enamel,lod);
    if (face==2 || key%3==2) sconce(m,f,face==2 ? 1.072f : w-1.072f,3.073f,lod);
    if (lod) return;
    if (w>4.65f && key%3!=1) meter(m,f,face==2 ? 1.725f : w-1.725f,key%2);
    m.surface=iron;
    m.block(f,{{0,top-.53f},{w,top-.495f}},.012f,.056f);
    m.surface=key%2 ? enamel : copper;
    for (float u:{.24f,w-.24f})
        m.block(f,{{u-.034f,top-.614f},{u+.034f,top-.428f}},0,.077f);
}

inline void rear(MeshBuilder& m,const Wall& wall,const OfficeParams& p,int lod,int face=2) {
    if (lod>=2) return;
    if (p.outline.curved()) return returnBay(m,wall,p,face,lod);
    const auto& [f,w]=wall;
    const auto& s=p.facade;
    const auto key=rng::hash(p.seed,0x145D);
    const bool wide=p.outline.shape==town::Profile::StreetWing && p.outline.tilt>=16;
    const float y=s.groundHeight;
    m.surface=cement;
    m.block(f,{{0.f,y-.192f},{w,y-.06f}},0,.15f,lod ? kFront : kNoBack);
    if (!wide) m.block(f,{{0,.013f},{w,.184f}},0,.061f,lod ? kFront : kNoBack);
    downpipe(m,f,.378f,s,key%3 ? iron : enamel,lod);
    if (w>=14.f) downpipe(m,f,w-.378f,s,key%2 ? iron : copper,lod);
    sconce(m,f,w*.19f,3.073f,lod);
    if (w>=13.3f) sconce(m,f,w*.81f,3.073f,lod);
    if (lod) return;
    // Keep detail flush to the wall and the stair run on the broad
    // street wing completely clear, even when the lower shop is absent.
    if (!wide || w>11.f) {
        meter(m,f,1.492f,key%3!=0);
        meter(m,f,w-1.855f,key%3==0);
    }
    m.surface=iron;
    m.block(f,{{.45f,3.406f},{w-.45f,3.449f}},.034f,.077f);
    if (key%3==0) m.block(f,{{.45f,3.499f},{w-.45f,3.532f}},.063f,.096f);
    const int n=std::max(2,int(w/2.39f));
    for (int i=0;i<n;++i) {
        const float u=w*float(i+.5f)/n;
        m.block(f,{{u-.034f,3.381f},{u+.034f,3.555f}},0,.109f);
    }
    const float x=w*(key%2 ? .27f : .69f);
    m.surface=enamel;
    m.block(f,{{x-.295f,3.282f},{x+.295f,3.597f}},0,.168f);
    m.surface=iron;
    m.block(f,{{x-.223f,3.303f},{x+.223f,3.575f}},.132f,.18f);
    m.surface=copper;
    m.face(f,{{x-.066f,3.403f},{x+.066f,3.476f}},.184f);
}

template<class Point>
void pendant(MeshBuilder& m,const Point& point,glm::vec3 side,float x,std::uint64_t key) {
    constexpr glm::vec3 up(0,1,0);
    const auto wire=[&](float x,float sag) {
        m.surface=iron;
        auto a=point(x,0,sag);
        for (int i=1;i<=6;++i) {
            const auto b=point(x,i/6.f,sag);
            // Continuous cable with shared edges, no internal caps.
            const auto across=side*.011f,above=up*.011f;
            const auto c=(a+b)*.5f,step=(b-a)*.5f;
            m.quad(c-across,above,step);
            m.quad(c+across,step,above);
            m.quad(c-above,step,across);
            m.quad(c+above,across,step);
            a=b;
        }
    };
    wire(x,.247f);
    if (key%3) wire(x+.17f,.353f);
    if (key%4==0) return;
    const auto c=point(x,.5f,.247f);
    m.box(c-up*.071f,{.025f,.092f,.025f});
    m.surface=enamel;
    m.box(c-up*.177f,{.224f,.041f,.177f});
    m.surface=copper;
    m.box(c-up*.218f,{.193f,.017f,.149f});
    m.surface=lamp;
    const auto prev=m.windowId;
    m.windowId=kEntryLight;
    m.box(c-up*.258f,{.137f,.039f,.104f},kAllFaces&~kTop);
    m.windowId=prev;
}

// A line spans two separate buildings. The endpoints sit in the
// stockroom lintels at their actual heights, even on an inclined lot.
inline void span(MeshBuilder& m,const Placement& front,const Placement& back) {
    std::optional<Bend> bend;
    if (front.outline.curved()) bend.emplace(front,back);
    const auto key=rng::hash(front.seed,0xCAC4);
    const float halfX=.5f*std::min(front.footprint.size().x,back.footprint.size().x);
    const auto point=[&](float x,float t,float sag) {
        const auto side=glm::vec2(front.forward.y,-front.forward.x);
        const auto a=bend ? bend->wall(x,true) : front.footprint.min.y;
        const auto b=bend ? bend->wall(x,false) : -back.footprint.min.y;
        const auto v=front.centre+side*x+front.forward*glm::mix(a,b,t);
        const float y=glm::mix(front.base,back.base,t)+3.426f-4.f*t*(1.f-t)*sag;
        return glm::vec3(v.x,y,v.y);
    };
    const glm::vec3 side(front.forward.y,0,-front.forward.x);
    const float x=halfX*(key%2 ? .367f : -.367f);
    pendant(m,point,side,x,key);
}

inline void across(MeshBuilder& m,const std::vector<Placement>& sites,const fire::Cell* damage,
                   bool desert,int lod) {
    const auto broken=[&](const Placement& p) {
        const auto* burn=damage ? damage->find(p.seed) : nullptr;
        return burn && (burn->ruined() || !burn->breaches.empty());
    };
    for (std::size_t i=0;i+1<sites.size();++i) {
        const auto& a=sites[i];
        if (a.outline.shape!=town::Profile::StreetWing) continue;
        const auto& b=sites[i+1];
        if (b.outline.shape!=town::Profile::RearWing || a.plot!=b.plot || broken(a) || broken(b)) continue;
        if (!lod) span(m,a,b);
        if (shaded(a,desert)) courtyardShade(m,a,b,lod);
    }
}

} // namespace gen::parcel::alley
