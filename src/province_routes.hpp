#pragma once

#include "province.hpp"

namespace terrain { class Island; }
namespace town {
class Plan;
struct RoadNet;
struct Railway;
struct LocalRail;

namespace province {

// Survey bends, branch sites and the finished vertical alignment
// against the same sustained grade limits.
inline constexpr double gradeLimit(bool motorway) { return motorway ? .066 : .084; }

void buildRoutes(const Plan&,std::span<const Sketch>,terrain::Island&,RoadNet&);
void surveyLevels(RoadNet&);
void buildRail(const Plan&,std::span<const Sketch>,terrain::Island&,Railway&,LocalRail&,std::vector<Railway>&);

}
}
