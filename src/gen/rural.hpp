// The countryside of a cell (pure): post-and-rail fences along both sides of arterials through
// farmland (field edges stay open; gaps where a farm track meets the road), and farmsteads (a barn and a
// farmhouse in the farmyard of each farm whose site is farmland, off the main roads).
#pragma once

#include "gen/fence.hpp"
#include "plan.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace gen {

struct Farmstead {
    glm::dvec2 site, front;  // world; the farmhouse and barn face `front`
    glm::dvec2 side;         // unit, from the barn to the house
    std::uint64_t seed;
};
std::vector<Farmstead> farmsteadsIn(const town::Plan& plan, grid::CellCoord cell);

void addRuralFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod,
                    std::vector<FencePanel>* panels = nullptr);

}  // namespace gen
