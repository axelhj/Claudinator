#pragma once

#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

// The terrain's top triangles are already in out, including the raised forest canopy.
void addFarRoads(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin,
                 double size, int quads, bool smallTile);

void addMetroSkyline(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin, double size);

}  // namespace gen
