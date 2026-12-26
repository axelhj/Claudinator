#pragma once

#include "gen/placement.hpp"
#include "plots.hpp"

namespace gen {

void planPatio(Placement& p, const terrain::Island& land, const town::Plot& plot, glm::dvec2 origin);
void drawPatio(MeshBuilder& m, const Placement& p, int lod);
std::vector<LocalBox> patioBoxes(const Placement& p);

} // namespace gen
