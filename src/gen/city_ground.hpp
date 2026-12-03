// Downtown ground (pure): concrete slabs between the streets (out to kPaveReach from a street,
// fading over the last 10 m) (the terrain shader
// paves where the mesh says, terrain.glsl), but on the plaza round the town centre and on park
// plots: a few downtown plots stay unbuilt as small parks (lawn, trees and bushes, a hedge
// round them with gaps in the middle of each side).
#pragma once

#include "grid.hpp"
#include "plan.hpp"

#include <vector>

namespace gen {

inline constexpr float kParkShare = 0.07f;  // of downtown plots
inline constexpr double kPaveReach = 40.0;  // m from a street's corridor

inline constexpr bool pavedDistrict(town::District district) {
    return district == town::District::Downtown || district == town::District::Midtown ||
           district == town::District::InnerResidential || district == town::District::Commercial;
}

bool isPark(const town::Plot& plot);

// Where a cell's ground is paved (the parks of it and its neighbours gathered once).
class CityGround {
public:
    CityGround(const town::Plan& plan, grid::CellCoord cell);
    float paved(glm::dvec2 p) const;  // 1 paved, 0 not (world xz)

private:
    const town::Plan& plan_;
    town::RoadView roads_;
    std::vector<town::PlotView> plots_;
    std::vector<const town::Plot*> parks_, parking_;
    std::vector<const town::Road*> streets_;  // streets near the cell
    bool downtown_ = false;  // any downtown near the cell
};

}  // namespace gen
