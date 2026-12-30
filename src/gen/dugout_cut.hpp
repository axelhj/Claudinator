#pragma once

#include "../dugout.hpp"
#include "grid.hpp"
#include "scene.hpp"

namespace gen {

void cutPaving(std::vector<Vertex>& mesh,glm::vec2 centre,glm::vec2 front,glm::vec2 half,float height);

// Clip the ground before appending the trench itself. Both triangle lists
// use the owning cell's local XZ coordinates and absolute elevation.
void cutDugout(std::vector<Vertex>& mesh, grid::CellCoord cell, const battle::Dugout& d);
void cutDugout(std::vector<glm::vec3>& mesh, grid::CellCoord cell, const battle::Dugout& d);

}
