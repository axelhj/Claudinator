// Parked cars of one cell (pure, thread-safe): along street kerbs (both sides, facing the
// traffic, kJunctionClear from junctions and road ends, a little from sharp bends),
// beside houses facing their street, in front of warehouses and next to barns. Kerb slots are
// owned by the cell their centre lies in and seeded by (road, segment, slot, side), so
// neighbouring cells agree. The cars are instanced like plants (gen/plants.hpp).
#pragma once

#include "gen/cell.hpp"
#include "gen/plants.hpp"
#include "rng.hpp"

#include <vector>

namespace gen {

inline constexpr double kKerbSlot = 6.5;        // m per kerbside parking space
inline constexpr double kJunctionClear = 10.0;  // m kept free round junctions and road ends

std::vector<Plant> parkCars(const town::Plan& plan, grid::CellCoord cell,
                            const std::vector<Placement>& buildings);

// A car model (work = vans and pickups mostly) and a paint, as parked cars pick them.
Model pickModel(Rng& r, bool work);
glm::vec3 pickPaint(Rng& r);

}  // namespace gen
