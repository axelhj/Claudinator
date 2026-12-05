// The airfields' detail in a cell (pure, thread-safe; town/airfields.hpp): the runway (asphalt
// at the airstrip, concrete at the base) with its markings (edge lines, centre line dashes,
// threshold bars, aiming points; not at LOD 2), the concrete apron with a yellow taxi line, a
// big barn-style hangar (red at the airstrip, olive grey at the base) open towards the runway,
// and a control tower by the gate. Pieces go to the cell holding their centre.
#pragma once

#include "gen/colliders.hpp"
#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <array>
#include <vector>

namespace gen {

inline constexpr float kApronLift = 0.025f;

// The hangar on an airfield's apron, in its frame (u along the runway, v across, y up from the pad).
struct Hangar {
    double u = 0.0, front = 0.0, back = 0.0;  // its middle along u; the door's v and the back wall's
    double half = 22.0;                       // half its width along u
    double eave = 11.0, rise = 5.0;
    double doorHalf = 18.0, doorHeight = 8.5;
};
Hangar hangarOf(const town::Airfield& a);
std::array<glm::dvec2, 2> barracksOf(const town::Airfield& a);

void addAirfields(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);
// The hangar's walls and roof and the tower, as collider boxes (cell-local).
void airfieldBoxes(std::vector<ColliderBox>& out, const town::Plan& plan, grid::CellCoord cell);

}  // namespace gen
