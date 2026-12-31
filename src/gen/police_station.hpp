#pragma once

#include "gen/interior.hpp"
#include "precinct.hpp"

namespace gen::station {

Placement reserve(const town::Plan& plan,const town::Precinct& site,const town::PlotRef& plot,glm::dvec2 origin);
BuildingParams model(const Placement& placement);
void draw(MeshBuilder& m,const OfficeParams& p,int lod);
void core(InteriorPlan& p);
struct Reception {
    float side,span,x,z;
    explicit Reception(const InteriorPlan& p) {
        const auto bounds=p.floors.front().bounds.inset(.38f);
        side=p.stairs->centre().x<0 ? 1.f : -1.f;
        span=std::min(2.42f,(bounds.max.x-1.6f)*.5f);
        x=1.38f+span;
        z=bounds.max.y-2.37f;
    }
};
void interiorSigns(MeshBuilder& m,const InteriorPlan& plan,int level);
std::vector<LocalBox> roofFixtures(Footprint box,float height,std::uint64_t seed);

}
