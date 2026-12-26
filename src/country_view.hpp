#pragma once
#include "views.hpp"
#include "plan.hpp"

namespace views {
inline View countryLane(View v, const town::Plan& plan) {
    const auto& land = plan.island();
    const auto base = town::layoutAt(land.mainCentre() - land.beachDir() * 215000.0);
    for (int z = -4; z <= 4; ++z) {
        for (int x = -4; x <= 4; ++x) {
            const auto cell = base + glm::ivec2(x, z);
            if (town::settlementDistrict(plan, cell) != town::District::Rural) continue;
            const auto tile = plan.layout(cell);
            if (!tile || tile->plots.size() < 7) continue;
            const auto& plot = tile->plots[tile->plots.size() / 2];
            const auto gate = plot.centre + plot.front * (0.5 * plot.size.y + plot.verge + 3.0);
            const auto eye = gate - plot.right() * 53.0;
            v.pos = {float(eye.x), 16.0f, float(eye.y)};
            v.target = {float(gate.x), 2.0f, float(gate.y)};
            return v;
        }
    }
    return ridgeCountryView(v, land);
}

}
