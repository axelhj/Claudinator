// The countryside's other towns (pure, doubles, metres). Up to kTowns towns on dry, gentle
// land kTownMin..kTownMax from the town centre, kTownSpacing apart and clear of the roads
// already routed, and kIslandTowns on the second island; then up to kVillages villages
// anywhere on the mainland and kIslandVillages on the second island, kVillageSpacing from
// every other. A town is a residential neighbourhood with a small centre and one or two more
// round it; a village one smaller neighbourhood with narrow streets, no centre. Each is
// linked, by a road routed over the land (route.hpp), to the nearest town or village already
// linked on its land: a town by highway, a village by a country road (buildRoads joins the
// ends to their streets). The second island's first town has no road yet. The neighbourhoods
// are appended to the home town's, each with its town's index.
#pragma once

#include "neighbourhood.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace town {

inline constexpr int kTowns = 5, kVillages = 45;              // on the mainland
inline constexpr int kIslandTowns = 1, kIslandVillages = 10;   // on the second island
inline constexpr double kTownMin = 4500.0, kTownMax = 13000.0, kTownSpacing = 3500.0;
inline constexpr double kVillageSpacing = 3000.0;  // m from a village to any other town
inline constexpr double kCountryWidth = 8.0;       // a village's road, two lanes

struct Town {
    glm::dvec2 centre{0.0};
    int firstHood = 0, hoods = 0;  // its neighbourhoods: [firstHood, firstHood + hoods)
    int linkedTo = -1;             // the town its road comes from; -1: none (the home town, the island's first)
    bool far = false;              // on the second island
    bool village = false;          // one small neighbourhood, linked by a country road
    std::vector<glm::dvec2> route;  // from linkedTo's centre to this one's, over the land (none if unlinked)
};

// The home town (index 0, every neighbourhood so far) and the others; appends their hoods.
std::vector<Town> placeTowns(const terrain::Island& island, std::vector<Neighbourhood>& hoods);

}  // namespace town
