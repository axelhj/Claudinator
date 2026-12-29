                                                                                               
                                                                                                         
                                                                                      
#pragma once

#include "gen/fence.hpp"
#include "gen/placement.hpp"
#include "plan.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace gen {

// Shared between the draped paving and the vegetation in each touched cell.
struct FarmLane {
    glm::dvec2 centre;
    FrontWalk path;

    bool covers(glm::dvec2 p, float room) const {
        return path.covers(glm::vec2(p-centre),room);
    }
};

struct Farmstead {
    glm::dvec2 site, front;                                               
    glm::dvec2 side;                                            
    std::uint64_t seed;

    std::array<FarmLane,2> pads() const {
        const auto lane=[](glm::dvec2 from, glm::dvec2 axis, float length, float halfWidth) {
            return FarmLane{from,{glm::vec2(axis),{}, {0,length},halfWidth,halfWidth}};
        };
        return {lane(site+18.*front-19.*side,side,35.f,1.95f), lane(site,front,16.05f,1.85f)};
    }
};
std::vector<Farmstead> farmsteadsIn(const town::Plan& plan, grid::CellCoord cell, double margin = 0.);
std::vector<FarmLane> farmLanesNear(const town::Plan& plan, grid::CellCoord cell,
                                    const std::vector<Placement>& buildings);

void addRuralFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod,
                    std::vector<FencePanel>* panels = nullptr, const fire::Cell* damage = nullptr);

}                  
