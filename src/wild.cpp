#include "wild.hpp"

#include "noise.hpp"
#include "rng.hpp"

#include <algorithm>

namespace town {

Land landAt(const terrain::Island& island, const RoadNet& roads, glm::dvec2 p) {
    const double out = glm::length(glm::max(glm::max(roads.lo - p, p - roads.hi), glm::dvec2(0.0)));
    constexpr double kNear = kFarmBelt * 0.4 - 300.0;  // the edge never comes closer than this
    if (out < kNear) return {};
    const std::uint64_t s = rng::hash(island.seed(), 0x3D1D);
    const double edge = kFarmBelt * (1.0 + 0.6 * noise::fbm(s, p / 1800.0, 3));
    Land land;
    land.cultivation = 1.0 - glm::smoothstep(edge - 300.0, edge + 300.0, out);
    const terrain::Sample t = island.sample(p);
    land.cultivation *= 1.0 - glm::smoothstep(0.3, 0.7, t.weight[std::size_t(terrain::Landscape::Mountains)]);
    land.cultivation *= 1.0 - 0.6 * glm::smoothstep(0.5, 0.9, t.weight[std::size_t(terrain::Landscape::Hills)]);
    land.cultivation *= 1.0 - glm::smoothstep(110.0, 200.0, t.height);
    if (land.cultivation >= 1.0) return land;
    const double n = noise::fbm(s + 1, p / 1500.0, 3) + 0.25 * noise::fbm(s + 2, p / 400.0, 2);
    land.heath = glm::smoothstep(0.1, 0.25, n + 0.35 * glm::smoothstep(120.0, 400.0, t.height)) * (1.0 - land.cultivation);
    return land;
}

}  // namespace town
