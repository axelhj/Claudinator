// The countryside of a cell (pure): crop colours for the terrain, fences and dry-stone walls
// along field edges (each edge drawn by the cell holding its middle, some left open), post-and-
// rail fences along both sides of arterials through farmland, and farmsteads (a barn and a
// farmhouse in the farmyard of each farm whose site is farmland, off the main roads).
#pragma once

#include "mesh.hpp"
#include "plan.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace gen {

glm::vec4 cropAt(const town::Plan& plan, glm::dvec2 p);  // see gen::CropFn

struct Farmstead {
    glm::dvec2 site, front;  // world; the farmhouse and barn face `front`
    glm::dvec2 side;         // unit, from the barn to the house
    std::uint64_t seed;
};
std::vector<Farmstead> farmsteadsIn(const town::Plan& plan, grid::CellCoord cell);

void addRuralFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod);

}  // namespace gen
