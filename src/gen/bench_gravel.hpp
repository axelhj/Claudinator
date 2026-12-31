#pragma once

#include "terrain.hpp"

namespace gen {

// Slope used for the ground material. Keep soil on gentle benches and
// expose broken rock where the road has cut deep into the hillside.
inline float benchGravel(const terrain::Island& land,glm::dvec2 p,double level) {
    if (level<=150. || land.desert()) return 0.f;
    const auto depth=std::abs(land.groundBeforeRoadCuts(p)-level);
    return .44f*float(glm::smoothstep(.75,7.,depth));
}

}
