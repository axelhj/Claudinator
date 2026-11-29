// Long roads over the land (pure, doubles, metres): A* on a kRoutePitch grid of terrain samples
// (lazily taken), sea and cliffs (steep within 40 m of a node) ruled out, climbs costed by
// slope, mountains and `penalty` (> 0: extra cost per metre, e.g. through neighbourhoods)
// avoided. The grid path is then simplified to straight runs that keep to dry, gentle ground
// (corners too tight for a 90 m radius dropped where they can be), and its corners rounded
// (radius up to kRouteCorner). From exactly `a` to exactly `b`; empty
// if no way within kRouteMargin of their bounds.
#pragma once

#include "terrain.hpp"

#include <glm/glm.hpp>

#include <functional>
#include <vector>

namespace town {

inline constexpr double kRoutePitch = 120.0;
inline constexpr double kRouteMargin = 2500.0;
inline constexpr double kRouteMaxSlope = 0.11;  // between grid nodes
inline constexpr double kRouteCorner = 160.0;

// maxSlope: between grid nodes; climbs cost as (slope / (0.64 maxSlope))².
std::vector<glm::dvec2> routeOverLand(const terrain::Island& island, glm::dvec2 a, glm::dvec2 b,
                                      const std::function<double(glm::dvec2)>& penalty, double maxSlope = kRouteMaxSlope);

}  // namespace town
