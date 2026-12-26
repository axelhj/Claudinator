#pragma once

#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

bool hasLayoutBuildings(const town::Plan& plan, glm::ivec2 cell);

struct TerrainSurface;
void addRoadBed(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell,
                const TerrainSurface& surface, const town::RoadView& view);
                                                                             
void addFarRoads(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin,
                 double size, const TerrainSurface& surface, bool smallTile);

}                  
