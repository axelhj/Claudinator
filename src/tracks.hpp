// Farm tracks (pure, doubles, metres): every farmstead (a farm whose site is farmland, off the
// main roads) gets a dirt track from its farmyard to the road network. It leaves the yard to
// the front (the farm's v), then runs along field edges (the farm grid's lines, where the
// grass margins are) and crosses at most half a field to the nearest road, ending where it
// first meets one. Corners are rounded. Crop fields, trees and roadside fences keep off it.
#pragma once

#include "fields.hpp"
#include "neighbourhood.hpp"
#include "roads.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace town {

inline constexpr double kTrackHalf = 1.3;  // m, half the track's width (two wheel ruts)

struct Track {
    int farmI = 0, farmJ = 0;
    std::vector<glm::dvec2> pts;  // from the farmyard to a road's centre line
    glm::dvec2 lo{0.0}, hi{0.0};  // bounds of pts
};

// The farm has a farmstead (a barn and a farmhouse at its site): in the countryside, 40 m or
// more off the main roads and within kFarmReach of some road (its track's end).
inline constexpr double kFarmReach = 1200.0;
bool hasFarmstead(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                  const RoadNet& roads, const Farm& f);

std::vector<Track> buildTracks(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                               const RoadNet& roads);

// Distance from p to the nearest track's centre line (max() when none is near: tracks whose
// bounds lie over `within` away are skipped).
double trackDistance(const std::vector<Track>& tracks, glm::dvec2 p, double within = 50.0);

}  // namespace town
