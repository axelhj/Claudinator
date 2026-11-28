// The missions of a seed (pure, deterministic): 5 series of 15, each series' starts mostly round
// its home neighbourhood (downtown for Red and the taxi fares, three other neighbourhoods for
// the rest). Every point lies on a road of the largest connected part of the network, so it
// can be driven to. Crime series alternate checkpoint runs (3-6 points, 150-500 m apart) and
// deliveries (1.5-5 km from pick-up to drop-off: against the clock, in a car kept unwrecked, or
// with a chaser); fares run 0.8-3 km. Givers stand on a sidewalk; points are on the carriageway.
#pragma once

#include "missions/mission.hpp"
#include "plan.hpp"

#include <array>
#include <vector>

namespace missions {

// Indices of the roads in the largest set joined by shared vertices.
std::vector<int> connectedRoads(const town::RoadNet& net);
// Each series' home neighbourhood (an index into plan.hoods()).
std::array<int, kSeries> seriesHomes(const town::Plan& plan);
// All kMissions; missions[i].id == i.
std::vector<Mission> generateMissions(const town::Plan& plan);
// Marks each start on a debugMap image (rgb, size x size) in its series colour.
void mapMissions(const std::vector<Mission>& ms, std::vector<std::uint8_t>& rgb, int size, double half);

}  // namespace missions
