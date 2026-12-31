#pragma once

#include "roads.hpp"

namespace town {
// Two 3.5 m lanes with a hard shoulder before the guard beam.
inline constexpr double kPassWidth=8.6;
inline constexpr double kMountainApron=8.;
inline constexpr double kPassBatter=.62;
bool mountainRoad(const Road& road);
bool engineeredPass(const Road& road);
bool spanInCell(const Road& road,const Viaduct& span,grid::CellCoord cell);
void surveyedPass(Road& road,glm::dvec2 ends,RoadProfile profile);
void gradeMountainRoads(RoadNet& net, const terrain::Island& land, const std::vector<glm::dvec2>& joins);
}
