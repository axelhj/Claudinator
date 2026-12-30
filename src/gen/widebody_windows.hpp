#pragma once

#include "gen/flight_deck.hpp"
#include "gen/shapes.hpp"

namespace gen::widebody {

// Split the original skin into paint, gasket and glass. Keeping the same
// curved surface at their common edges avoids floating trim or decals.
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

// One windscreen, one corner light and an aft sliding window on each
// side. The two forward panes meet at a sloping post on the curved nose.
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
    for (float inset:{0.f,.036f}) {
        const auto& edge=inset==0.f ? paint : flight_deck::rubber;
        const auto trim=[&](auto field) {
            finish(out,split(piece,[&](glm::vec3 p){return field(frame.pattern(p))-inset;}),edge,detailed);
        };
        trim([&](glm::vec3 p){return p.y-(aft ? 6.78f : front ? 6.60f+.085f*std::abs(p.x) : 6.71f);});
        trim([&](glm::vec3 p){return (aft ? 7.43f : 7.50f)-p.y;});
        if (aft) {
            trim([](glm::vec3 p){return p.z-26.85f-.19f*(p.y-7.f);});
            trim([](glm::vec3 p){return 27.93f-p.z;});
        } else if (front) {
            trim([](glm::vec3 p){return std::abs(p.x)-.056f;});
            trim([](glm::vec3 p){return -post(p)-.068f;});
        } else {
            trim([](glm::vec3 p){return post(p)-.068f;});
            trim([](glm::vec3 p){return p.z-28.07f;});
        }
    }
    finish(out,piece,glass,detailed);
}

inline void windows(Out& out,const Vertex* triangle,bool detailed,const Surface& paint,const Surface& glass,const Frame& frame={}) {
    Patch patch(triangle,triangle+3);
    // The fuselage has an existing ring at the post separating the side
    // windows from the wraparound portion of the windscreen.
    if (std::max({triangle[0].pos.z,triangle[1].pos.z,triangle[2].pos.z})<=frame.origin.z) {
        pane(out,std::move(patch),Pane::Aft,frame,detailed,paint,glass);
    } else {
        pane(out,split(patch,[&](glm::vec3 p){ return post(frame.pattern(p)); }),Pane::Front,frame,detailed,paint,glass);
        pane(out,std::move(patch),Pane::Corner,frame,detailed,paint,glass);
    }
}
} // namespace glazing
} // namespace gen::widebody
