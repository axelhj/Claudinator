// The countryside's other towns (pure, doubles, metres). First kCities cities on the mainland
// (at least kCityMin from the town centre) and kIslandCities on the second island,
// kCitySpacing apart; then up to kTowns towns on dry, gentle land kTownMin..kTownMax from the
// town centre, kTownSpacing apart and clear of the roads already routed; then up to kVillages
// villages anywhere on the mainland and kIslandVillages on the second island, kVillageSpacing
// from every other. A city is a downtown (a grid of short blocks kCityCore round its centre,
// offices, lofts and some towers) with three or four neighbourhoods round it; a town a
// residential neighbourhood with a small centre and one or two more round it; a village one
// smaller neighbourhood with narrow streets, no centre. Each is
// linked, by a road routed over the land (route.hpp), to the nearest town or village already
// linked on its land: a city or town by highway, a village by a country road (buildRoads joins
// the ends to their streets); both wind (route.hpp: Wind). The second island's first city has no road yet. The neighbourhoods
// are appended to the home town's, each with its town's index.
#pragma once

#include "neighbourhood.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace town {

inline constexpr int kCities = 6, kTowns = 10, kVillages = 80;  // on the mainland
inline constexpr int kIslandCities = 3, kIslandVillages = 18;  // on the second island
inline constexpr double kCityMin = 15000.0, kCitySpacing = 6000.0;
inline constexpr double kCityReach = 340.0, kCityCore = 290.0;  // its downtown, and the grid in it
// A metropolis: in kTwinChance % of seeds the mainland's first city gets a twin kTwinSpacing
// off (a second downtown with its own neighbourhoods round it, the first facing the first
// city's downtown, closer than rings usually allow), so the two grow into one.
inline constexpr unsigned kTwinChance = 60;
inline constexpr double kTwinSpacing = 1350.0;
// The bridge's ends lie kBridgeLand inland of the strait's coasts on its axis; the roads come
// straight at them from kBridgeLead further in.
inline constexpr double kBridgeLand = 900.0, kBridgeLead = 300.0;
inline constexpr double kTownMin = 4500.0, kTownMax = 13000.0, kTownSpacing = 3500.0;
inline constexpr double kVillageSpacing = 3000.0;  // m from a village to any other town
inline constexpr double kCountryWidth = 8.0;       // a village's road, two lanes

inline constexpr double kRegionalRoadReach = 10000.0;

struct Town {
    glm::dvec2 centre{0.0};
    int firstHood = 0, hoods = 0;  // its neighbourhoods: [firstHood, firstHood + hoods)
    int linkedTo = -1;             // the town its road comes from; -1: none (the home town)
    bool far = false;              // on the second island
    bool village = false;          // one small neighbourhood, linked by a country road
    bool city = false;             // a downtown and neighbourhoods round it
    int population = 0;           // settlement or metro, before its building layout
    bool twin = false;             // a city grown into the one before it (a metropolis)
    // Its route crosses the strait from bridgeA (mainland) to bridgeB (the island): a bridge.
    bool bridged = false;
    glm::dvec2 bridgeA{0.0}, bridgeB{0.0};
    std::vector<glm::dvec2> route;  // from linkedTo's centre to this one's, over the land (none if unlinked)
};

// The home town (index 0, every neighbourhood so far) and the others; appends their hoods.
std::vector<Town> placeTowns(const terrain::Island& island, std::vector<Neighbourhood>& hoods, int metroPopulation = 0);

}  // namespace town
