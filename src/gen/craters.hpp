#pragma once

#include "gen/colliders.hpp"

namespace gen {
struct TerrainSurface;
struct PavingHit { float radius=0.f; int sections=0; };
PavingHit pavingHit(const town::Plan& plan,glm::dvec2 at,float maxRadius=5.8f);
void craterPaving(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell,
                  TerrainSurface& surface,const fire::Cell* damage);
std::vector<glm::vec3> collisionSurface(const town::Plan& plan,grid::CellCoord cell,
                                        const std::vector<Placement>& buildings,const fire::Cell* damage);
}
