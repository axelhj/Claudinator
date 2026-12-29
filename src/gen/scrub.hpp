#pragma once

#include "gen/plants.hpp"
#include "gen/meadow.hpp"
#include "noise.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

// A thicket is seeded independently of the tree lottery. It can spread into
// clearings, open heath and rough pasture even where no trees can grow.
// Sample one extra row around the cell so young shoots can cross the seam.
template<class Clear>
void addScrub(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
              const town::MetroPark* park, const Clear& clear) {
    constexpr int n = 16;
    constexpr double spacing = grid::kCellSize / n;
    const auto origin = grid::cellOrigin(cell);
    const auto& island = plan.island();
    const auto seed = rng::hash(plan.seed(), 0x5C2B);
    for (int j = -1; j <= n; ++j) for (int i = -1; i <= n; ++i) {
        const glm::ivec2 g(cell.x * n + i, cell.z * n + j);
        Rng r(rng::hash(seed, g.x, g.y));
        const double x = r.uniform(), z = r.uniform();
        const auto centre = (glm::dvec2(g) + glm::dvec2(x,z)) * spacing;
        if (glm::distance(centre, glm::clamp(centre, origin, origin + grid::kCellSize)) > 5.) continue;

        // Leave glades between stands. Wind-exposed high ground carries
        // lower, warmer scrub, and fewer shoots near the alpine limit.
        const auto patch = float(noise::fbm(seed, centre / 63., 2));
        const auto water = island.watershed().sample(centre);
        const float stream = water ? streamBank(*water) : 0.f;
        const float chance = .08f + .66f * glm::smoothstep(-.28f, .29f, patch);
        if (!r.chance(glm::mix(chance, .93f, stream))) continue;
        const bool garden = park && park->coverage(centre) > .18f;
        if (garden ? !r.chance(.33f) : plan.metro().district(centre) != town::District::Rural) continue;
        const double h = island.ground(centre);
        if (h < 2.5 || h > 940. || !clear(centre)) continue;
        const float exposure = glm::smoothstep(310.f, 890.f, float(h));
        if (r.chance(.83f * exposure)) continue;
        const auto region = town::hoodAt(island, plan.hoods(), centre);
        if (!garden && region.hood >= 0 && !region.green) continue;
        const auto land = plan.land(centre);
        const bool grazed = !region.green && land.cultivation > .5;
        if (grazed && !r.chance(.25f)) continue;

        const float low = std::max({exposure, float(land.heath) * .68f, grazed || garden ? .65f : 0.f});
        const float clearing = garden ? 0.f : meadowAt(island, centre).opening;
        const float compact = std::max(stream, clearing);
        const float size = r.uniform(1.05f, 2.53f) * (1.f - .39f * std::max(compact, low));
        const float warm = std::clamp(r.uniform(-.24f,.75f) + .43f * low, 0.f, 1.f);
        const auto colour = glm::mix(glm::vec3(.76f,.91f,.86f), glm::vec3(1.24f,.96f,.63f), warm);
        const int count = r.range(2, 5) + int(std::round(2.f * stream));
        const double bearing = r.uniform(0.f, 6.283185f);
        for (int k = 0; k < count; ++k) {
            // The dominant plant shades smaller, irregularly spaced shoots.
            const double a = bearing + k * 2.40 + r.uniform(-.55f,.55f);
            const double reach = k == 0 ? 0. : r.uniform(1.1f, 1.8f) * size;
            const auto p = centre + glm::dvec2(std::cos(a), std::sin(a)) * reach;
            const auto model = Model(int(Model::BushA) + int(r.below(3)));
            const float scale = k == 0 ? size : std::max(.39f, size * r.uniform(.28f,.76f));
            const float yaw = r.uniform(0.f, 6.283185f);
            const auto tint = colour * r.uniform(.83f,1.14f);
            if (grid::cellAt(p.x,p.y) != cell || (k && !clear(p))) continue;
            if (plan.onAirfield(p, 20.) || plan.onHarbour(p, 10.) || plan.nearRail(p, 10.) ||
                plan.waterReserved(p, 2.) || town::slopeAt(island, p) > .53) continue;
            const double y = k == 0 ? h : island.ground(p);
            if (y < 2.5) continue;
            if (plan.farmland(p, false)) {
                const auto f = plan.farmAt(p);
                const auto field = f.fieldOf(p);
                if (field == glm::ivec2(0) || town::cropOf(f, field) != town::Crop::Pasture) continue;
            }
            out.push_back({model, {float(p.x-origin.x), float(y), float(p.y-origin.y)}, yaw, scale, tint});
        }
    }
}

}
