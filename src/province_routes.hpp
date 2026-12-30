#pragma once

#include "province.hpp"

namespace terrain { class Island; }
namespace town {
class Plan;
struct RoadNet;
struct Railway;
struct LocalRail;

namespace province {

// Build roads before noding the local street grid. Survey tracks after
// road profiles exist so the train clears the actual crossing surface.
void buildRoutes(const Plan&,std::span<const Sketch>,terrain::Island&,RoadNet&);
void surveyLevels(RoadNet&);
void buildRail(const Plan&,std::span<const Sketch>,terrain::Island&,Railway&,LocalRail&,std::vector<Railway>&);

}
}
