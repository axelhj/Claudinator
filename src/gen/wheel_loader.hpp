#pragma once

#include "gen/car.hpp"
#include "quarry.hpp"

namespace gen::loader {

// Half extents are symmetric about the axles; the bucket projects
// further than the counterweight, so its collision hull is asymmetric.
inline constexpr CarSpec spec{7.28f,3.62f,.9f,3.18f,1.31f,.35f,11200.f,
                              {1.81f,1.92f,4.59f},760.f,2400.f,5.1f,.024f,true,Model::WheelLoader};
inline constexpr glm::vec3 workLamp{.796f,3.373f,.986f};
inline constexpr CarCabin cabin{{0,2.04f,-.21f},{.98f,0,.70f},-.48f,1.21f,1.57f};
void park(std::vector<Plant>& cars,const terrain::Quarry& site,grid::CellCoord cell);
glm::mat4 steering(float steer);
std::array<std::vector<glm::vec3>,3> hull(float bottom);
std::vector<Vertex> wheel();
CarParts parts(bool parked,bool close);

}
