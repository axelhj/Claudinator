// The parcels reserved for public parking in the town and streamed districts.
#pragma once

#include "plots.hpp"

#include <utility>

namespace town {

struct Railway;

glm::dvec2 parkingHalf(const Plot& plot);
std::pair<double, double> parkingHeights(const terrain::Island& land, const Plot& plot);
void reserveParking(std::vector<Plot>& plots, const terrain::Island& land, const Railway* rail = nullptr);

}  // namespace town
