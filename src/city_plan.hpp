// Policy for neighbourhood density, building mix and district adjacency.
#pragma once

#include "gen/building.hpp"
#include "metro.hpp"

#include <array>

namespace town {

enum class Showcase { None, Highways, Farms, Industry, Airports, Dirt };

class CityPlan {
public:
    using BuildingWeights = std::array<float, gen::kBuildingTypes>;
    virtual ~CityPlan() = default;
    virtual float density(District district, grid::Zone zone, float base) const = 0;
    virtual BuildingWeights buildings(District district, grid::Zone zone, BuildingWeights base) const = 0;
    virtual float adjacency(District a, District b) const = 0;
};

const CityPlan& defaultCityPlan();

}  // namespace town
