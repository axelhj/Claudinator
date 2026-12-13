                                                                              
#pragma once

#include "plots.hpp"

#include <utility>

namespace town {

struct Railway;
struct RoadNet;
bool parkingClearOfRoads(const Plot& plot, const RoadNet& roads);
bool plotClearOfHighways(const Plot& plot, const RoadNet& roads);

inline constexpr int kGarageDecks = 4;
inline constexpr float kGarageRise = 3.35f, kGarageRamp = 3.7f, kGarageLanding = 4.65f;

glm::dvec2 parkingHalf(const Plot& plot);
std::pair<double, double> parkingHeights(const terrain::Island& land, const Plot& plot);
void reserveParking(std::vector<Plot>& plots, const terrain::Island& land, const Railway* rail = nullptr, const RoadNet* roads = nullptr);

}                   
