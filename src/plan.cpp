#include "plan.hpp"

#include <algorithm>
#include <array>

namespace town {

Plan::Plan(std::uint64_t seed) : island_(seed), hoods_(placeNeighbourhoods(island_)) {}

grid::Zone Plan::zoneAt(glm::dvec2 p) const {
    const Region r = hoodAt(island_, hoods_, p);
    return r.hood < 0 ? grid::Zone::Rural : hoods_[std::size_t(r.hood)].zone;
}

std::vector<std::uint8_t> debugMap(const Plan& plan, int size) {
    std::vector<std::uint8_t> rgb = terrain::debugMap(plan.island(), size);
    const double texel = 2.0 * grid::kWorldHalf / size;
    const auto at = [&](int x, int y) {
        return glm::dvec2(-grid::kWorldHalf + (x + 0.5) * texel,
                          -grid::kWorldHalf + (y + 0.5) * texel);
    };
    constexpr std::array<glm::dvec3, 5> kZone{{{0.85, 0.25, 0.25},   // Downtown
                                               {0.95, 0.6, 0.2},     // Office
                                               {0.95, 0.9, 0.35},    // Residential
                                               {0.55, 0.45, 0.75},   // Industrial
                                               {0.0, 0.0, 0.0}}};
    const auto blend = [&](int x, int y, glm::dvec3 c, double a) {
        for (int k = 0; k < 3; ++k) {
            std::uint8_t& v = rgb[(std::size_t(y) * size + x) * 3 + k];
            v = std::uint8_t(std::clamp(glm::mix(v / 255.0, c[k], a), 0.0, 1.0) * 255.0 + 0.5);
        }
    };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const glm::dvec2 p = at(x, y);
            if (plan.island().shore(p) < 0.0) continue;
            const Region r = hoodAt(plan.island(), plan.hoods(), p);
            if (r.green) blend(x, y, {0.1, 0.3, 0.1}, 0.35);
            else if (r.hood >= 0) blend(x, y, kZone[std::size_t(plan.hoods()[std::size_t(r.hood)].zone)], 0.45);
        }
    for (const Neighbourhood& h : plan.hoods()) {
        const glm::ivec2 c((h.centre + grid::kWorldHalf) / texel);
        for (int dy = -3; dy <= 3; ++dy)
            for (int dx = -3; dx <= 3; ++dx) {
                const glm::ivec2 q = c + glm::ivec2(dx, dy);
                if (q.x >= 0 && q.y >= 0 && q.x < size && q.y < size) blend(q.x, q.y, {0, 0, 0}, 1.0);
            }
    }
    return rgb;
}

}  // namespace town
