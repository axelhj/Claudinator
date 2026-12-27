#pragma once

#include "gen/trails.hpp"
#include "gen/vegetation.hpp"
#include "rng.hpp"

namespace gen {

template<class Context>
void parkTrees(Context& c) {
    const auto* park = c.plan.metroPark(town::layoutAt(c.origin + grid::kCellSize * .5));
    if (!park || glm::distance(park->centre, c.origin + grid::kCellSize * .5) > park->radius.x + 212.) return;
    const auto& land = c.plan.island();
    const glm::dvec2 side(-park->along.y, park->along.x);
    const auto open = [&](glm::dvec2 p, double room) {
        return c.owns(p) && !c.plan.waterReserved(p, 3.) && c.clear(p, room, 5.f) && c.clearOfTrees(p, room);
    };
    for (const double sign : {-1., 1.}) {
        for (int i = -int(park->radius.x * .8 / 23.); i <= int(park->radius.x * .8 / 23.); ++i) {
            if (i == 0) continue;
            const auto p = park->centre + park->along * (i * 23.) + side * (sign * 10.);
            if (!open(p, 5.) || onTrail(park, p, 3.)) continue;
            Rng r(rng::hash(c.plan.seed(), 0x7A11, int(park->centre.x), int(sign), i));
            const auto m = r.chance(.73f) ? Model::GrandHardwood : Model::GrandPine;
            const float scale = matureScale(m, r.uniform(28.f, 34.f));
            const glm::vec2 local(p - c.origin);
            c.out.push_back({m, {local.x, float(land.ground(p)), local.y}, r.uniform(0.f, 6.28f),
                             scale, {r.uniform(.87f, 1.1f), r.uniform(.89f, 1.08f), .89f}});
        }
        if (!c.bushes) continue;
        for (int i = -5; i <= 5; ++i) {
            if (i == 0) continue;
            const auto p = park->centre + park->along * (i * 32.) + side * (sign * 3.55);
            if (open(p, 1.8)) c.bench(p, -side * sign, land.ground(p));
        }
    }
    const auto& path = park->promenade;
    for (std::size_t k = 1; k + 1 < path.size(); k += 2) {
        const auto p = path[k] + side * 8.5;
        if (!open(p, 5.) || onTrail(park, p, 3.)) continue;
        Rng r(rng::hash(c.plan.seed(), 0x7A12, int(park->centre.x), k));
        const auto model = r.chance(.65f) ? Model::GrandHardwood : Model::GrandPine;
        const glm::vec2 local(p - c.origin);
        c.out.push_back({model, {local.x, float(land.ground(p)), local.y}, r.uniform(0.f, 6.28f),
                         matureScale(model, r.uniform(22.f, 32.f)), {.92f, 1.03f, .89f}});
    }
    if (c.bushes) for (std::size_t k = 2; k + 1 < path.size(); k += 4) {
        const auto axis = glm::normalize(path[k + 1] - path[k - 1]);
        const glm::dvec2 inland(-axis.y, axis.x);
        const auto p = path[k] + inland * 4.;
        if (open(p, 2.) && !onTrail(park, p, 1.4)) c.bench(p, -inland, land.ground(p));
    }
}

}
