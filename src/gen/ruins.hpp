#pragma once

#include "damage.hpp"
#include "gen/colliders.hpp"

namespace gen {
void placeBuilding(std::vector<Vertex>& v,std::size_t first,const Placement& p);
void burnFacade(std::vector<Vertex>& v,std::size_t first,const fire::Structure& damage);
void drawRuin(MeshBuilder& m,const Placement& p,const fire::Structure& ruin,int lod);
void ruinBoxes(CellColliders& out,const Placement& p,const fire::Structure& ruin);
void burntTrees(std::vector<Vertex>& mesh,Instances& plants,const fire::Cell& cell,int lod);
}
