#pragma once

#include "gen/building.hpp"
#include "plots.hpp"

#include <utility>

namespace town {

// Each selected neighbourhood spans several short blocks. Core tiles get one
// adjacent pair, with a second centre only occasionally farther out.
inline bool historicBlocks(std::uint64_t salt, bool centre, int x, int z) {
    const auto key = rng::hash(salt, 0x5704E);
    if (!centre && key % 6) return false;
    if (key & 16) std::swap(x, z);
    if (key & 32) x = 3 - x;
    if (key & 64) z = 3 - z;
    return x == 1 && (z == 1 || (centre && z == 0));
}

// Lots from one side of a street are emitted consecutively, even across a
// streaming cell boundary. Verify the common corner after roads and parks
// have removed some lots and avoid querying a neighbouring cell's cache.
inline std::uint8_t partyWalls(const std::vector<Plot>& plots, int index, bool (*park)(const Plot&)) {
    const auto& a = plots[index];
    std::uint8_t mask = 0;
    for (int i : {index-1, index+1}) {
        if (i < 0 || i >= int(plots.size())) continue;
        const auto& b = plots[i];
        if (b.hood != a.hood || glm::dot(a.front,b.front) < .999999 || park(b) ||
            b.parking != ParkingUse::None || b.site != PublicSite::None || b.civic || b.square) continue;
        if (glm::distance(a.corner(2),b.corner(3)) < .001) mask |= 1u << 1;
        if (glm::distance(a.corner(3),b.corner(2)) < .001) mask |= 1u << 3;
    }
    return mask;
}

inline float stoneCoverage(const Neighbourhood& hood, glm::dvec2 at) {
    if (!hood.oldTown || hood.mediterranean || hood.reach <= 0.) return 0.f;
    const auto radius = glm::distance(at, hood.centre) / hood.reach;
    return float(1. - glm::smoothstep(.48, .98, radius));
}

inline gen::StoneHouse stoneStyle(std::uint64_t seed, const Neighbourhood& hood, const Plot& plot) {
    const float coverage = stoneCoverage(hood, plot.centre);
    if (coverage <= 0.f || plot.size.x < 6.8 || plot.size.y < 8.) return gen::StoneHouse::None;
    Rng variation(rng::hash(plot.seed, 0xB10C));
    if (!variation.chance(coverage)) return gen::StoneHouse::None;
    const auto district = rng::hash(seed, int(hood.centre.x), int(hood.centre.y));
    return variation.chance(district & 1 ? .84f : .16f)
        ? gen::StoneHouse::Limestone : gen::StoneHouse::Brownstone;
}

}
