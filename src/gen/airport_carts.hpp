#pragma once

#include "gen/car.hpp"
#include "airfields.hpp"
#include "grid.hpp"

namespace gen::cart {

// The gate lane stays clear. Each bay is owned by its vehicle centre's
// streaming cell, even where an apron overlaps a cell boundary.
inline constexpr double kBays=town::kGateU-10.5, kSpacing=2.8;
inline glm::dvec2 stand(const town::Airfield& field,Model model) {
    return field.at(kBays+(model==Model::GoKart ? .5 : -.5)*kSpacing,field.apronTo()-6.);
}
void park(std::vector<Plant>& cars,const town::Airfield& field,grid::CellCoord cell);
CarSpec spec(Model model);
CarCabin cabin(Model model);
glm::mat4 steering(Model model,float steer);
std::array<std::vector<glm::vec3>,3> hull(Model model,float bottom);
std::vector<Vertex> wheel(Model model);
CarParts parts(Model model,bool parked,bool close);

}
