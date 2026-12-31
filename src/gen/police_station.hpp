#pragma once

#include "gen/interior.hpp"
#include "precinct.hpp"

namespace gen::station {

Placement reserve(const town::Plan& plan,const town::Precinct& site,const town::PlotRef& plot,glm::dvec2 origin);
BuildingParams model(const Placement& placement);
void draw(MeshBuilder& m,const OfficeParams& p,int lod);
void core(InteriorPlan& p);
std::vector<LocalBox> roofFixtures(Footprint box,float height,std::uint64_t seed);

}
