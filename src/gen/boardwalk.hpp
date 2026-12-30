#pragma once
#include "gen/terrain_mesh.hpp"
#include "gen/plants.hpp"

namespace gen {
void addBoardwalks(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell,int lod,
                   const TerrainSurface& surface,bool collision=false);
void clearBoardwalks(std::vector<Plant>& plants,const town::Plan& plan,grid::CellCoord cell);
}
