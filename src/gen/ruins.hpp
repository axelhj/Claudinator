#pragma once

#include "damage.hpp"
#include "gen/colliders.hpp"

namespace gen {
struct InteriorPlan;

// Skyline updates only have the saved fire state. Resolve the building
// type once the placement is available, including for older saves.
inline bool ruinCandidate(const fire::Structure& s) {
    return s.ruined() || (s.house && s.stage==fire::Stage::Scorched && s.bottom<0.f);
}
inline bool useRemains(const Placement& p,const fire::Structure& s) {
    return s.ruined() || (p.type==BuildingType::Villa && ruinCandidate(s));
}
inline float heapPeak(glm::vec2 size,float floors,fire::Stage stage) {
    const float roof=.35f+.013f*std::min(size.x,size.y);
    if (stage==fire::Stage::Collapsed) return roof;
    return stage==fire::Stage::Rubble ? roof+.54f+.59f*floors : roof+.15f+.23f*floors;
}
void rubbleWall(MeshBuilder* mesh,CellColliders* collision,const Placement& p,const fire::Structure& s,
                const InteriorPlan& plan,int lod,const terrain::Island* land=nullptr,glm::dvec2 origin={});
void placeBuilding(std::vector<Vertex>& v,std::size_t first,const Placement& p);
void burnFacade(std::vector<Vertex>& v,std::size_t first,const fire::Structure& damage);
void drawRuin(MeshBuilder& m,const Placement& p,const fire::Structure& ruin,int lod);
void ruinBoxes(CellColliders& out,const Placement& p,const fire::Structure& ruin);
void burntTrees(std::vector<Vertex>& mesh,Instances& plants,const fire::Cell& cell,int lod);
}
