// The countryside's other towns (pure, doubles, metres). Up to kTowns sites on dry, gentle
// land kTownMin..kTownMax from the town centre, kTownSpacing apart and clear of the roads
// already routed. Each is a town (a residential neighbourhood with a small centre and one or
// two more round it) or a village (one smaller neighbourhood, no centre). Each is linked, by a
// road routed over the land (route.hpp), to the nearest town already linked: every link a
// highway (buildRoads joins the ends to their streets). Up to kIslandTowns more stand on the
// second island, linked among themselves; the first there has no road yet. The
// neighbourhoods are appended to the home town's, each with its town's index.
#pragma once

#include "neighbourhood.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace town {

inline constexpr int kTowns = 5;
inline constexpr int kIslandTowns = 3;
inline constexpr double kTownMin = 4500.0, kTownMax = 13000.0, kTownSpacing = 3500.0;

struct Town {
    glm::dvec2 centre{0.0};
    int firstHood = 0, hoods = 0;  // its neighbourhoods: [firstHood, firstHood + hoods)
    int linkedTo = -1;             // the town its road comes from; -1: none (the home town, the island's first)
    bool far = false;              // on the second island
    std::vector<glm::dvec2> route;  // from linkedTo's centre to this one's, over the land (none if unlinked)
};

// The home town (index 0, every neighbourhood so far) and the others; appends their hoods.
std::vector<Town> placeTowns(const terrain::Island& island, std::vector<Neighbourhood>& hoods);

}  // namespace town
