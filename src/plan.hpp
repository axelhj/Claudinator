// The town plan of one seed (pure, read-only once built, shared by the cell workers): the
// island, its neighbourhoods, the zone of every point, and the road network.
#pragma once

#include "grid.hpp"
#include "neighbourhood.hpp"
#include "roads.hpp"
#include "terrain.hpp"

#include <cstdint>
#include <vector>

namespace town {

class Plan {
public:
    explicit Plan(std::uint64_t seed);

    const terrain::Island& island() const { return island_; }
    std::uint64_t seed() const { return island_.seed(); }
    const std::vector<Neighbourhood>& hoods() const { return hoods_; }
    const RoadNet& roads() const { return roads_; }
    Region region(glm::dvec2 p) const { return regionAt(island_, hoods_, p); }
    // The building mix at p: its neighbourhood's zone, or Rural in the countryside.
    grid::Zone zoneAt(glm::dvec2 p) const;

private:
    terrain::Island island_;
    std::vector<Neighbourhood> hoods_;
    RoadNet roads_;
};

// terrain::debugMap with the plan drawn over it: neighbourhoods tinted by zone, greenbelts
// darker, roads, centres as dots.
std::vector<std::uint8_t> debugMap(const Plan& plan, int size);

}  // namespace town
