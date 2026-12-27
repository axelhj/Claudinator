#pragma once

#include "gen/placement.hpp"

namespace gen {

void addDistantBuilding(MeshBuilder& mesh, const Placement& building, const BuildingParams& model);
inline void addDistantBuilding(MeshBuilder& mesh, const Placement& building) {
    addDistantBuilding(mesh, building, building.model());
}

}                  
