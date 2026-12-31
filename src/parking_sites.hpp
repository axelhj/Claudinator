                                                                              
#pragma once

#include "plots.hpp"

#include <utility>

namespace town {

class Plan;
class Survey;
void removeRoadConflicts(std::vector<Plot>& plots, const Plan& plan,const Survey* survey);
struct Railway;
struct RoadNet;
struct Road;
bool parkingClearOfRoads(const Plot& plot, const RoadNet& roads);
bool footprintClearOfRoad(glm::dvec2 centre, glm::dvec2 front, glm::dvec2 half, const Road& road);
bool plotClearOfRoads(const Plot& plot, const RoadNet& roads);
bool plotClearOfHighways(const Plot& plot, const RoadNet& roads);

inline constexpr int kGarageDecks = 4;
inline constexpr float kGarageRise = 3.35f, kGarageRamp = 5.1f, kGarageLanding = 7.25f;

glm::dvec2 parkingHalf(const Plot& plot);
std::pair<double, double> parkingHeights(const terrain::Island& land, const Plot& plot);
void reserveParking(std::vector<Plot>& plots, const terrain::Island& land, const Railway* rail = nullptr, const RoadNet* roads = nullptr);

}                   
