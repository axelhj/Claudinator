#pragma once

#include "province.hpp"

namespace town {

class Plan;
class MetroLayout;
struct RoadNet;
struct Neighbourhood;
struct Town;
struct Plot;

namespace province {

// Resolve the chart-space sketches before routing. The assigned anchors
// are public street vertices, in the same coordinates as the terrain.
void buildTowns(const Plan&,std::span<Sketch>,MetroLayout&,RoadNet&,std::vector<Neighbourhood>&,
                std::vector<Town>&,std::vector<Plot>&);

// Meet the streamed business boulevards on surveyed spans where a
// second at-grade connection to the same city is available.
void installFlyovers(const Plan&,RoadNet&);

} // namespace province
} // namespace town
