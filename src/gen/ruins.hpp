#pragma once

#include "damage.hpp"
#include "gen/colliders.hpp"

namespace gen {
struct InteriorPlan;
void rubbleWall(MeshBuilder* mesh,CellColliders* collision,const Placement& p,const fire::Structure& s,
                const InteriorPlan& plan,int lod,const terrain::Island* land=nullptr,glm::dvec2 origin={});
void placeBuilding(std::vector<Vertex>& v,std::size_t first,const Placement& p);
void burnFacade(std::vector<Vertex>& v,std::size_t first,const fire::Structure& damage);
void drawRuin(MeshBuilder& m,const Placement& p,const fire::Structure& ruin,int lod);
void ruinBoxes(CellColliders& out,const Placement& p,const fire::Structure& ruin);
void burntTrees(std::vector<Vertex>& mesh,Instances& plants,const fire::Cell& cell,int lod);
}
