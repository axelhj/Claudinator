#pragma once

#include "gen/placement.hpp"
#include "gen/armoury_site.hpp"
#include "grid.hpp"

namespace terrain { class Island; }
namespace gen { struct TerrainSurface; struct ColliderBox; }

namespace gen::armoury {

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
                           grid::CellCoord cell,const terrain::Island& land,const TerrainSurface* surface,int lod,
                           std::vector<Site>* counters=nullptr);

} // namespace gen::armoury
