#pragma once
#include "gen/building_condition.hpp"

#include <cmath>

namespace gen {

// Follow the actual low edges of a pitched roof. A hip has four gutters,
// a gable two. The elbow, clips and shoe share the same pipe centreline.
inline void roofDrainage(MeshBuilder& m,Footprint box,float height,float overhang,int front,
                         bool hip,bool frontGable,std::uint64_t seed,int lod) {
    if (lod>=2) return;
    const auto walls=footprintWalls(box.min,box.max,0);
    const bool zinc=(rng::hash(seed,0x21B)&1)!=0;
    const Surface metal{Material::Aluminum,zinc ? glm::vec3(.54f,.56f,.55f) : glm::vec3(.19f,.17f,.155f)};
    for (int i=0;i<4;++i) {
        const int face=(i+4-front)%4;
        if (!hip && (face%2)!=int(frontGable)) continue;
        const auto& [f,w]=walls[i];
        const float reach=hip ? overhang : 0.f;
        m.surface=metal;
        m.block(f,{{-reach,height-.125f},{w+reach,height+.014f}},overhang-.054f,overhang+.085f,
                lod ? kFront|kBottom : kAllFaces);
        if (hip && face%2) continue;
        const float x=seed%2 ? .19f : w-.19f;
        const float head=height-.42f;
        m.block(f,{{x-.048f,.24f},{x+.048f,head}},.047f,.143f,lod ? kFront : kAllFaces);
        m.beam(f.at(x-.048f,head-.03f,.047f),f.at(x-.048f,height-.12f,overhang-.039f),
               f.right*.096f,f.out*.096f);
        if (lod) continue;
        m.block(f,{{x-.048f,.16f},{x+.048f,.26f}},.047f,.29f,kAllFaces);
        m.surface={Material::Aluminum,{.12f,.134f,.14f}};
        for (float y=.68f;y<head;y+=2.35f)
            m.block(f,{{x-.064f,y},{x+.064f,y+.043f}},0,.157f);
    }
}

inline Rect entrance(const Wall& wall,const FacadeSpec& s) {
    const float edge=std::min(s.corner,wall.width*.25f);
    const auto bays=repeatAlong(wall.width-2.f*edge,s.bay);
    const float left=edge+bays.step*float(bays.count/2);
    return openingIn({{left,0},{left+bays.step,s.groundHeight}},s.doorSpec);
}

// Bake the projection of the lantern into the metre-space UVs of adjacent
// faces. It then follows the house through placement, rotation and rebasing.
// The three distances fit into 10 + 9 + 5 bits in sixteenths of a metre.
inline void porchSpill(std::vector<Vertex>& vertices, std::size_t first, glm::vec3 light) {
    for (auto k=first; k+2<vertices.size(); k+=3) {
        auto& a=vertices[k];
        if (a.windowId || a.material<unsigned(Material::Concrete) || a.material>unsigned(Material::Aluminum))
            continue;
        auto& b=vertices[k+1];
        auto& c=vertices[k+2];
        if (b.windowId || c.windowId || b.material!=a.material || c.material!=a.material) continue;
        const auto lo=glm::min(a.pos,glm::min(b.pos,c.pos)), hi=glm::max(a.pos,glm::max(b.pos,c.pos));
        const auto gap=glm::clamp(light,lo,hi)-light;
        if (glm::dot(gap,gap)>3.4f) continue;
        const auto delta=light-a.pos;
        const float depth=glm::dot(delta,a.normal);
        if (depth<=0.f) continue;
        const auto u=b.pos-a.pos, v=c.pos-a.pos;
        const auto s=b.uv-a.uv, t=c.uv-a.uv;
        const float area=glm::dot(glm::cross(u,v),a.normal);
        if (area<1e-6f || std::abs(std::abs(s.x*t.y-s.y*t.x)-area)>.002f) continue;
        const float x=glm::dot(glm::cross(delta,v),a.normal)/area;
        const float y=glm::dot(glm::cross(u,delta),a.normal)/area;
        const auto centre=glm::round((a.uv+x*s+y*t+glm::vec2(16,8))*16.f);
        if (centre.x<0 || centre.x>=1024 || centre.y<0 || centre.y>=512) continue;
        const auto offset=std::max(1u,unsigned(std::round(depth*16.f)));
        a.windowId=b.windowId=c.windowId=0x5D000000u | (unsigned(centre.x)<<14)
                                      | (unsigned(centre.y)<<5) | offset;
    }
}

inline void porchLight(MeshBuilder& m,const Wall& wall,const FacadeSpec& s,int lod,
                       std::size_t first,bool active) {
    if (lod || !s.door) return;
    const auto opening=entrance(wall,s);
    const float x=opening.min.x-.22f;
    if (x<.3f) return;
    const auto& f=wall.frame;
    if (active) porchSpill(m.vertices(),first,f.at(x,1.732f,.18f));
    m.surface={Material::Aluminum,{.15f,.14f,.126f}};
    m.block(f,{{x-.105f,1.54f},{x+.105f,1.94f}},0,.08f);
    for (float h : {1.56f,1.86f})
        m.block(f,{{x-.102f,h},{x+.102f,h+.044f}},.075f,.236f);
    for (const float side : {-1.f,1.f}) {
        const float a = x + side * .081f;
        m.block(f,{{a-.009f,1.604f},{a+.009f,1.86f}},.198f,.217f);
    }
    m.surface={active ? Material::Lamp : Material::TrimPaint,{1.f,.72f,.41f}};
    m.block(f,{{x-.079f,1.604f},{x+.079f,1.86f}},.08f,.21f);
}

// Anchor the portico to the entrance bay, which is off-centre on even grids.
inline void lobbyPortal(MeshBuilder& m,const Wall& wall,const FacadeSpec& s,int lod,bool canopy) {
    if (lod>=2 || !s.door) return;
    const auto door=entrance(wall,s);
    const auto& f=wall.frame;
    const float x=door.centre().x, y=std::min(3.35f,s.groundHeight-.42f);
    const float half=std::min({door.w()*.5f+.63f,x-.12f,wall.width-x-.12f});
    if (half<.72f) return;
    const bool brass=rng::hash(s.seed,0xB241)%3==0;
    const Surface metal{Material::Aluminum,brass ? glm::vec3(.63f,.44f,.24f) : glm::vec3(.38f,.43f,.48f)};
    if (canopy) {
        m.surface=metal;
        m.block(f,{{x-half,y},{x+half,y+.14f}},0,.90f);
        if (!lod) {
            m.surface={Material::Aluminum,{.087f,.09f,.096f}};
            m.block(f,{{x-half+.04f,y-.083f},{x+half-.04f,y}},0,.83f);
            m.surface={Material::Lamp,{1.f,.9f,.72f}};
            m.block(f,{{x-half+.21f,y-.099f},{x+half-.21f,y-.082f}},.61f,.694f);
        }
    }
    if (lod) return;
    for (const float side : {door.min.x-.075f,door.max.x+.075f}) {
        m.surface=metal;
        m.block(f,{{side-.065f,.025f},{side+.065f,y-.06f}},0,.132f);
        m.surface={Material::Concrete,{.29f,.30f,.32f}};
        m.block(f,{{side-.096f,0},{side+.096f,.28f}},0,.166f);
    }
    const float plate=door.min.x-.33f;
    if (plate<.22f) return;
    m.surface=metal;
    m.block(f,{{plate-.127f,1.19f},{plate+.127f,1.62f}},0,.045f);
    m.surface={Material::TrimPaint,{.043f,.057f,.06f}};
    m.face(f,{{plate-.095f,1.37f},{plate+.095f,1.58f}},.049f);
    for (int i=0;i<3;++i)
        m.face(f,{{plate-.078f,1.236f+i*.038f},{plate+.078f,1.254f+i*.038f}},.049f);
}
}
