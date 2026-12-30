#pragma once

#include "plan.hpp"
#include "province.hpp"

namespace town::province {

// Sample a stretch of shore near an inhabited area, not a circle around
// the old map origin. A port is admitted only after finding a dry road.
void buildPorts(const Plan&,std::span<const Sketch>,terrain::Island&,RoadNet&,std::vector<Harbour>&);

} // namespace town::province
