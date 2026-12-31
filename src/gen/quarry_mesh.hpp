#pragma once

#include "quarry.hpp"
#include "scene.hpp"

namespace gen {
struct TerrainSurface;

void addQuarry(std::vector<Vertex>& out,const terrain::Quarry& site,glm::dvec2 origin,
               const TerrainSurface& surface,int lod,bool collision=false);
}
