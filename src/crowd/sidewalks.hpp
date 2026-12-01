// The sidewalk graph (pure, built once per seed), in the lane graph's form (traffic::Lanes):
// a walkway each way along the middle of every sidewalk, trimmed back at junctions; links at
// each node join walkways round corners, and links that cross a road (the road's own mouth or
// another's) are marked `crossing` - walkers look for traffic before taking them. Dead ends
// are crossed straight over. At each neighbourhood square (gen/square.hpp) the walkways along
// its front split, and two loops lead through the square and back to them.
#pragma once

#include "plan.hpp"
#include "traffic/lanes.hpp"

namespace crowd {

inline constexpr float kWalkSpeed = 1.4f;  // m/s, the walkways' "speed"

traffic::Lanes buildSidewalks(const town::Plan& plan, const town::RoadView* view = nullptr);

// How busy the sidewalks are at p (Crowd::setBusy): 1 downtown and in the small centres, 0.45
// in office neighbourhoods, 0.2 in residential ones, 0.12 in industry, hardly any (0.03) in
// the country; 0.5 more within 70 m of a neighbourhood square.
float footfall(const town::Plan& plan, glm::dvec2 p);

}  // namespace crowd
