// Wild land (pure): the countryside is farmed only round the towns, kFarmBelt metres past the
// home town's road network and kTownBelt of that past the others' (the edge wandering with
// noise), and less on high, hilly or mountain ground;
// beyond that it is wild: forest on the hills and mountainsides (gen/forest.hpp) and open
// heath in patches, more of it higher up.
#pragma once

#include "roads.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

namespace town {

inline constexpr double kTownBelt = 0.6;  // the other towns' belts, of kFarmBelt
inline constexpr double kFarmBelt = 2500.0;

struct Land {
    double cultivation = 1.0;  // 1 farmed .. 0 wild; Plan::farmland needs > 0.5
    double heath = 0.0;        // 0 .. 1 open heath (on the wild land only)
};

Land landAt(const terrain::Island& island, const RoadNet& roads, glm::dvec2 p);

}  // namespace town
