#pragma once

#include "gen/interior.hpp"
#include "gen/parcel_clip.hpp"

#include <limits>

namespace gen::roof {

inline Footprint opening(const fire::Breach& b) {
    const glm::vec2 at(b.hit.x,b.hit.z);
    return {at-b.radius,at+b.radius};
}

// An exposed terrace can sit below another wing. Remove rooftop
// equipment on the highest deck, but never cut up through a tower.
inline float limit(float top,const InteriorPlan* plan) {
    if (plan && (plan->floors.back().top>top+.05f || (plan->hall && plan->hall->height>top+.05f)))
        return top+.38f;
    return std::numeric_limits<float>::max();
}

// Split local boxes around the same failed section as the roof mesh.
// A coarse solid represents the whole building, so keep its lower floors.
// Interior boxes already have separate floors, ceilings and equipment.
template<class Emit>
void split(LocalBox box,const std::vector<fire::Breach>& cuts,const InteriorPlan* plan,bool tower,Emit emit) {
    std::vector<LocalBox> parts;
    for (const auto& cut:cuts) {
        if (!cut.roof) continue;
        // Each coarse tower tier already has its own collision box.
        if (tower && box.min.y>=cut.top-.01f) continue;
        const auto low=plan ? cut.top-.45f : cut.bottom;
        const auto high=limit(cut.top,plan);
        const auto hole=opening(cut);
        if (box.max.y<=low || box.min.y>=high || box.max.x<=hole.min.x || box.min.x>=hole.max.x ||
            box.max.z<=hole.min.y || box.min.z>=hole.max.y) continue;
        if (parts.empty()) parts.push_back(box);
        std::vector<LocalBox> next;
        for (auto part:parts) {
            if (part.max.y<=low || part.min.y>=high) {
                next.push_back(part);
                continue;
            }
            if (part.max.y>high+.01f) {
                next.push_back({{part.min.x,high,part.min.z},part.max});
                part.max.y=high;
            }
            if (part.min.y<low-.01f)
                next.push_back({part.min,{part.max.x,low,part.max.z}});
            const Footprint bounds{{part.min.x,part.min.z},{part.max.x,part.max.z}};
            for (const auto& a:parcel::floorSections(bounds,{hole})) {
                if (glm::any(glm::lessThan(a.size(),glm::vec2(.01f)))) continue;
                next.push_back({{a.min.x,std::max(low,part.min.y),a.min.y},
                                {a.max.x,part.max.y,a.max.y}});
            }
        }
        if (next.empty()) return;
        parts=std::move(next);
    }
    if (parts.empty()) emit(box);
    else for (const auto& part:parts) emit(part);
}

inline void block(const InteriorPlan& plan,glm::vec3 lo,glm::vec3 hi,const auto& emit) {
    if (plan.breaches.empty()) return emit(lo,hi);
    split({lo,hi},plan.breaches,&plan,false,[&](LocalBox b){emit(b.min,b.max);});
}

inline void shell(const Placement& p,const ColliderBox& box,const fire::Structure& damage,const auto& emit) {
    const glm::vec2 right(p.forward.y,-p.forward.x);
    const auto offset=glm::vec2(box.centre.x,box.centre.z)-p.centre;
    const glm::vec3 c(glm::dot(right,offset),box.centre.y-p.base,glm::dot(p.forward,offset));
    split({c-box.half,c+box.half},damage.breaches,nullptr,p.type==BuildingType::HighRise,[&](LocalBox b) {
        const auto mid=(b.min+b.max)*.5f;
        const auto q=p.centre+right*mid.x+p.forward*mid.z;
        emit(ColliderBox{{q.x,p.base+mid.y,q.y},(b.max-b.min)*.5f,p.forward},b);
    });
}

// The conservative shell outside an active room also needs the hole.
// Preserve the real polygon when a rectangular section crosses a clipped
// corner of an angular parcel.
inline CellColliders colliders(grid::CellCoord cell,const Placement& p,const fire::Structure& damage,
                               const std::vector<ColliderBox>& parts) {
    CellColliders data;
    data.cell=cell;
    std::vector<Vertex> triangles;
    MeshBuilder m(triangles);
    for (const auto& box:parts) shell(p,box,damage,[&](ColliderBox piece,LocalBox b) {
        if (!p.outline.angular()) return data.boxes.push_back(piece);
        const auto shape=p.outline.ring(p.footprint.min,p.footprint.max);
        const auto ring=parcel::clip(shape,{{b.min.x,b.min.z},{b.max.x,b.max.z}});
        parcel::prism(m,ring.v,ring.count,b.min.y,b.max.y);
    });
    const glm::vec2 right(p.forward.y,-p.forward.x);
    for (const auto& v:triangles) {
        const auto q=p.centre+right*v.pos.x+p.forward*v.pos.z;
        data.triangles.push_back({q.x,p.base+v.pos.y,q.y});
    }
    return data;
}

} // namespace gen::roof
