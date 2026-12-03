#include "regions.hpp"

#include "rng.hpp"

#include <cmath>
#include <numbers>

namespace town {

RegionCatalogue catalogue(std::uint64_t seed) {
    RegionCatalogue out{};
    out[0] = {.worldSeed = seed, .terrainSeed = seed};
    constexpr double turn = 2.0 * std::numbers::pi / double(kRegionCount - 1);
    Rng orientation(rng::hash(seed, 0x7E610A));
    const double heading = orientation.uniform(0.0f, 6.2831853f);
    for (unsigned i = 1; i < out.size(); ++i) {
        Rng r(rng::hash(seed, 0x7E610B, i));
        const double a = heading + turn * double(i - 1) + r.uniform(-0.15f, 0.15f);
        const double distance = double(r.uniform(9000000.0f, 11400000.0f)) * grid::kTravelScale;
        const int halfX = r.range(480, 1953), halfZ = r.range(480, 1953);
        out[i] = {i, seed, rng::hash(seed, 0x7E610C, i),
                  distance * glm::dvec2(std::cos(a), std::sin(a)), {{halfX * grid::kTravelScale, halfZ * grid::kTravelScale}},
                  i == kMetroRegion ? 12000000 : r.range(90, i + 1 == kRegionCount ? 299 : 660) * 10000};
    }
    return out;
}

}  // namespace town
