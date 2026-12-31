#pragma once

#include "gen/airfield.hpp"

namespace gen::derelict {

void mesh(std::vector<Vertex>& out,const town::Plan&,grid::CellCoord,int lod,const TerrainSurface*);
void far(std::vector<Vertex>& out,const town::Plan&,glm::dvec2 origin,double size,const TerrainSurface&);
void boxes(std::vector<ColliderBox>& out,const town::Plan&,grid::CellCoord);

} // namespace gen::derelict
