#pragma once

#include "../dugout.hpp"
#include "scene.hpp"

namespace gen {

// Local coordinates. The player, the troop paths, and both meshes use the same
// level trench lip at y = 0. Only the terrain outside that lip follows the hill.
void addDugout(std::vector<Vertex>& out, const battle::Dugout& d, int lod);
void dugoutCollision(std::vector<glm::vec3>& triangles, const battle::Dugout& d);

}
