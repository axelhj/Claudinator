#pragma once

#include "roads.hpp"

namespace town {
bool mountainRoad(const Road& road);
void gradeMountainRoads(RoadNet& net, const terrain::Island& land, const std::vector<glm::dvec2>& joins);
}
