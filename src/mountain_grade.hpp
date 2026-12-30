#pragma once

#include "roads.hpp"

namespace town {
bool mountainRoad(const Road& road);
bool engineeredPass(const Road& road);
void surveyedPass(Road& road,glm::dvec2 ends,RoadProfile profile);
void gradeMountainRoads(RoadNet& net, const terrain::Island& land, const std::vector<glm::dvec2>& joins);
}
