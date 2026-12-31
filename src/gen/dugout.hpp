#pragma once

#include "../dugout.hpp"
#include "scene.hpp"

namespace gen {

void addDugout(std::vector<Vertex>& out, const battle::Dugout& d, int lod);
void dugoutCollision(std::vector<glm::vec3>& triangles, const battle::Dugout& d);

}
