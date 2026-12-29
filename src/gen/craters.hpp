#pragma once

#include "gen/colliders.hpp"

namespace gen {
std::vector<glm::vec3> collisionSurface(const town::Plan& plan,grid::CellCoord cell,
                                        const std::vector<Placement>& buildings,const fire::Cell* damage);
}
