#include "regions.hpp"

#include "rng.hpp"

#include <cmath>
#include <numbers>

namespace town {

RegionCatalogue catalogue(std::uint64_t seed) {
    RegionCatalogue out{};
    out[0] = {.worldSeed = seed, .terrainSeed = seed};
    constexpr double turn = 2.0 * std::numbers::pi / double(kDesertRegion - 1);
    Rng orientation(rng::hash(seed, 0x7E610A));
    const double heading = orientation.uniform(0.0f, 6.2831853f);
    for (unsigned i = 1; i < kDesertRegion; ++i) {
        Rng r(rng::hash(seed, 0x7E610B, i));
        const double a = heading + turn * double(i - 1) + r.uniform(-0.15f, 0.15f);
        const double distance = double(r.uniform(9000000.0f, 11400000.0f)) * grid::kTravelScale;
        const int halfX = r.range(480, 1953), halfZ = r.range(480, 1953);
        out[i] = {i, seed, rng::hash(seed, 0x7E610C, i),
                  distance * glm::dvec2(std::cos(a), std::sin(a)), {{halfX * grid::kTravelScale, halfZ * grid::kTravelScale}},
                  i == kMetroRegion ? 650000 : r.range(18, 60) * 10000};
    }
    // Give the outer desert coasts the same sea margin as Home. A smaller
    // rectangle clipped the two ends of the continent on rotated seeds.
    const auto direction=glm::normalize(out[1].origin);
    out[kDesertRegion]={kDesertRegion,seed,rng::hash(seed,0x7E610C,kDesertRegion),
                        out[1].origin+direction*94000000.,out[0].bounds,1650000};
    return out;
}


RegionCatalogue planet(std::uint64_t seed) {
    auto out=catalogue(seed);
    for (auto& f:out) {
        f.planetary=true;
        f.bounds.halfCells=glm::ivec2(kChartHalfCells);
        f.origin=kChartSpan*glm::dvec2(f.id%4,f.id/4);
    }
    return out;
}

Passage locate(const RegionFrame& from,glm::dvec2 p) {
    const auto offset=glm::floor(p/kChartSpan+.5);
    const int x=grid::floorMod(int(from.id%4)+int(offset.x),4);
    const int y=grid::floorMod(int(from.id/4)+int(offset.y),2);
    return {unsigned(y*4+x),p-offset*kChartSpan};
}

} // namespace town
