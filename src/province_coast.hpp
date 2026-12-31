#pragma once

#include "plan.hpp"
#include "province.hpp"

namespace town::province {

void buildPorts(const Plan&,std::span<const Sketch>,terrain::Island&,RoadNet&,std::vector<Harbour>&);

}
