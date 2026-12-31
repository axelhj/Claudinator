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

void buildTowns(const Plan&,std::span<Sketch>,MetroLayout&,RoadNet&,std::vector<Neighbourhood>&,
                std::vector<Town>&,std::vector<Plot>&);

void installFlyovers(const Plan&,RoadNet&);

}
}
