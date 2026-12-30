#pragma once

#include "gen/placement.hpp"
#include "grid.hpp"

namespace terrain { class Island; }
namespace gen { struct TerrainSurface; struct ColliderBox; }

namespace gen::armoury {

// The wide court reserves the back of the street wing for the stair.
// A cut belongs to just one terrain mesh, even at rotated plot edges.
inline constexpr float halfRun=3.35f, width=1.95f;
inline constexpr float ceiling=2.53f, left=-3.85f, right=3.85f, depth=4.88f;
inline glm::vec2 rear(const Placement& p) {
    return p.centre+glm::vec2(p.forward.y,-p.forward.x)*p.footprint.centre().x+p.forward*p.footprint.min.y;
}
inline bool fits(const Placement& p) {
    if (p.outline.shape!=town::Profile::StreetWing || p.outline.tilt<16 ||
        p.footprint.size().y<5.55f || p.footprint.size().x<8.6f || p.base-p.footing>1.91f ||
        p.footing<2.85f || p.dealership() || p.services || p.fuel) return false;
    // Keep both the room and the access in the same streaming cell.
    const auto centre=rear(p)+.5f*(depth-width)*p.forward;
    const auto span=glm::abs(glm::vec2(p.forward.y,-p.forward.x))*right+glm::abs(p.forward)*(.5f*(depth+width));
    return glm::all(glm::greaterThan(centre-span,glm::vec2(.18f))) &&
           glm::all(glm::lessThan(centre+span,glm::vec2(grid::kCellSize-.18)));
}

// Cell-local metres relative to the centre of the back wall at shop
// floor height. Positive Z enters the shop, X follows the descending run.
inline constexpr float start=-3.11f, end=1.58f, doorLeft=1.71f, doorRight=3.11f;
struct Site {
    glm::vec2 at,front;
    float floor,lip,rim,facade,facadeBase;
    int steps;
    glm::vec2 side() const { return {front.y,-front.x}; }
    glm::vec3 local(glm::dvec3 feet,glm::dvec2 origin) const {
        const auto d=glm::vec2(glm::dvec2(feet.x,feet.z)-origin)-at;
        return {glm::dot(d,side()),float(feet.y-floor),glm::dot(d,front)};
    }
    glm::vec3 point(glm::vec3 q) const {
        const auto d=at+side()*q.x+front*q.z;
        return {d.x,q.y+floor,d.y};
    }
    glm::dvec3 world(glm::vec3 q,glm::dvec2 origin) const {
        return glm::dvec3(point(q))+glm::dvec3(origin.x,0,origin.y);
    }
    bool inside(glm::vec3 q) const {
        if (q.y<-.35f) return false;
        if (q.z<0.f) return q.z> -width && std::abs(q.x)<halfRun && q.y<rim+.29f;
        return q.y<ceiling && q.x>=left && q.x<=right && q.z<depth;
    }
    bool counter(glm::vec3 q) const {
        return q.y>=-.18f && q.y<.58f && q.x> -2.97f && q.x<2.63f && q.z>1.45f && q.z<3.07f;
    }
};

inline float basement(const Placement& p) { return p.footing-2.67f; }

inline Site locate(const Placement& p) {
    const float y=basement(p);
    return {rear(p),p.forward,y,p.footing+.55f-y,p.base-y,p.footprint.size().y,p.base-y,0};
}

Site survey(const Placement& p,grid::CellCoord cell,const terrain::Island& land);
void cut(std::vector<Vertex>& ground,const Placement& p);
void collide(std::vector<ColliderBox>& out,const Site& shop);
void draw(std::vector<Vertex>& out,const Site& shop,int lod);

// Survey all foundations before cutting. The offsets in TerrainSurface
// refer to the uncut vertex array, so they cannot be used afterwards.
std::vector<float> install(std::vector<Vertex>& ground,const std::vector<Placement>& sites,
                           grid::CellCoord cell,const terrain::Island& land,const TerrainSurface* surface,int lod);

} // namespace gen::armoury
