#pragma once

#include "quarry.hpp"
#include "scene.hpp"

namespace gen {
struct TerrainSurface;

// Ground keeps its LOD coverage. The two UV components carry the
// exposed fraction and the proportion of loose fines on the stone.
inline constexpr std::uint32_t kQuarryGround=0x514d0000u;

void addQuarry(std::vector<Vertex>& out,const terrain::Quarry& site,glm::dvec2 origin,
               const TerrainSurface& surface,int lod,bool collision=false);
}
