#pragma once

#include "gen/plant_parts.hpp"
#include "plan.hpp"

namespace gen {

inline void addRiverStones(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell) {
    const auto& land = plan.island();
    const auto& water = land.watershed();
    const auto origin = grid::cellOrigin(cell);
    const auto nearby = water.reachesNear(origin + grid::kCellSize * 0.5);
    if (nearby.empty()) return;
    const auto roads = plan.roadsNear(cell, 20.0);
    for (const auto i : nearby) {
        const auto& reach = water.reaches()[i];
        if (reach.kind == terrain::Watercourse::Wetland) continue;
        Rng rng(rng::hash(reach.id, 0x570E));
        const double t = rng.uniform(0.13f, 0.87f);
        const double sign = rng.chance(0.5f) ? -1.0 : 1.0;
        const auto bank = glm::mix(reach.from.position, reach.to.position, t) + sign * water.bankOffset(i, t) * 1.05;
        if (grid::cellAt(bank.x, bank.y) != cell || plan.nearRail(bank, 10.0)) continue;
        const auto height = land.ground(bank);
        const auto hit = water.sample(bank);
        if (!hit || hit->signedBankDistance < 0.0 || height < hit->surface - 0.15 || height > hit->surface + 0.75) continue;
        if (std::any_of(roads.roads.begin(), roads.roads.end(), [&](const auto& road) {
            return !town::footprintClearOfRoad(bank, {1, 0}, glm::dvec2(6.0), *road.road);
        })) continue;
        const auto p = bank - origin;
        const glm::vec3 centre(float(p.x), float(height) - 0.04f, float(p.y));
        const float radius = rng.uniform(0.17f, 0.68f);
        const float tone = rng.uniform(0.62f, 0.93f);
        plant::blob(out, centre, radius * glm::vec3(1.0f, 0.55f, 0.85f), 0, 0.24f, rng, centre,
                    {Material::Rock, tone * glm::vec3(1.0f, 0.94f, 0.86f)});
    }
}

}
