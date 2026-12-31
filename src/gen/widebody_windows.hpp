#pragma once

#include "gen/flight_deck.hpp"
#include "gen/shapes.hpp"

namespace gen::widebody {

namespace glazing {
using Patch=std::vector<Vertex>;

template<class Distance>
Patch split(Patch& inside,Distance distance) {
    Patch outside,kept;
    if (inside.empty()) return outside;
    Vertex a=inside.back();
    float da=distance(a.pos);
    for (const auto& b:inside) {
        const float db=distance(b.pos);
        if ((da<0 && db>0) || (da>0 && db<0)) {
            const float t=da/(da-db);
            Vertex edge=a;
            edge.pos=glm::mix(a.pos,b.pos,t);
            edge.normal=glm::normalize(glm::mix(a.normal,b.normal,t));
            kept.push_back(edge);
            outside.push_back(edge);
        }
        if (db>=0) kept.push_back(b);
        if (db<=0) outside.push_back(b);
        a=b;
        da=db;
    }
    inside.swap(kept);
    return outside;
}

inline void finish(Out& out,const Patch& piece,const Surface& surface,bool detailed) {
    const bool clear=surface.material==Material::CarGlass;
    for (std::size_t i=2;i<piece.size();++i) {
        const auto cross=glm::cross(piece[i-1].pos-piece[0].pos,piece[i].pos-piece[0].pos);
        if (glm::length(cross)<1.e-6f) continue;
        for (auto k:{std::size_t(0),i-1,i}) {
            push(out,piece[k].pos,piece[k].normal,surface);
            if (clear && detailed) out.back().windowId=1u;
        }
        if (!clear && detailed)
            for (auto k:{std::size_t(0),i,i-1})
                push(out,piece[k].pos,-piece[k].normal,
                     surface.material==Material::Rubber ? surface : flight_deck::trim);
    }
}

enum class Pane { Front, Corner, Aft };
struct Frame {
    glm::vec3 origin{0.f,7.f,28.f}, scale{1.f};
    glm::vec3 pattern(glm::vec3 p) const {
        return glm::vec3(0.f,7.f,28.f)+(p-origin)/scale;
    }
};
inline constexpr Frame business{{0.f,2.32f,5.14f},{.422f,.50f,.64f}};
inline float post(glm::vec3 p) { return std::abs(p.x)-1.245f+.24f*(p.y-7.f); }

inline void pane(Out& out,Patch piece,Pane face,const Frame& frame,bool detailed,const Surface& paint,const Surface& glass) {
    if (piece.empty()) return;
    const bool front=face==Pane::Front, aft=face==Pane::Aft;
    const auto margins=[&](glm::vec3 point) {
        const auto p=frame.pattern(point);
        const float sill=aft ? 6.78f : front ? 6.60f+.085f*std::abs(p.x) : 6.71f;
        const float left=aft ? p.z-26.85f-.19f*(p.y-7.f) : front ? std::abs(p.x)-.056f : post(p)-.068f;
        const float right=aft ? 27.93f-p.z : front ? -post(p)-.068f : p.z-28.07f;
        return glm::vec4(p.y-sill,(aft ? 7.43f : 7.50f)-p.y,left,right);
    };
    constexpr float seal=.036f;
    for (float inset:{0.f,seal}) {
        const auto& edge=inset==0.f ? paint : flight_deck::rubber;
        for (int i=0;i<4;++i)
            finish(out,split(piece,[&](glm::vec3 p){return margins(p)[i]-inset;}),edge,detailed);
    }
    if (piece.size()<3) return;
    // Set just the glass back. Close the exposed edges with rubber, never
    // the internal seams where adjacent clipped triangles share a pane.
    const auto recessed=[&](const Vertex& v) { return v.pos-v.normal*(.024f*frame.scale.y); };
    for (std::size_t i=0;i<piece.size();++i) {
        const auto& a=piece[i];
        const auto& b=piece[(i+1)%piece.size()];
        const auto error=glm::max(glm::abs(margins(a.pos)-seal),glm::abs(margins(b.pos)-seal));
        if (!glm::any(glm::lessThan(error,glm::vec4(.00001f)))) continue;
        auto innerA=a, innerB=b;
        innerA.pos=recessed(a);
        innerB.pos=recessed(b);
        const auto normal=glm::cross(b.pos-a.pos,innerA.pos-a.pos);
        if (glm::length(normal)<1.e-6f) continue;
        auto outerA=a, outerB=b;
        outerA.normal=outerB.normal=innerA.normal=innerB.normal=glm::normalize(normal);
        finish(out,{outerA,outerB,innerB,innerA},flight_deck::rubber,detailed);
    }
    for (auto& vertex:piece) vertex.pos=recessed(vertex);
    finish(out,piece,glass,detailed);
}

inline void windows(Out& out,const Vertex* triangle,bool detailed,const Surface& paint,const Surface& glass,const Frame& frame={}) {
    Patch patch(triangle,triangle+3);
    if (std::max({triangle[0].pos.z,triangle[1].pos.z,triangle[2].pos.z})<=frame.origin.z) {
        pane(out,std::move(patch),Pane::Aft,frame,detailed,paint,glass);
    } else {
        pane(out,split(patch,[&](glm::vec3 p){ return post(frame.pattern(p)); }),Pane::Front,frame,detailed,paint,glass);
        pane(out,std::move(patch),Pane::Corner,frame,detailed,paint,glass);
    }
}
}
}
