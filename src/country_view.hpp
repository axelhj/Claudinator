#pragma once
#include "views.hpp"
#include "plan.hpp"

namespace views {
inline View intercityRoad(View v, const town::Plan& plan, bool aerial) {
    const auto& land = plan.island();
    for (const auto& road : plan.roads().roads) {
        if (!road.intercity || road.pts.size() < 12 || glm::length(road.pts.front()) < 830000.0) continue;
        const auto i = road.pts.size() / 2;
        const auto gate = road.pts[i];
        if (!plan.farmland(gate) || plan.onAirfield(gate, 3000.0)) continue;
        const auto along = glm::normalize(road.pts[i + 1] - gate);
        const auto side = glm::dvec2(-along.y, along.x);
        const auto eye = aerial ? gate - along * 860.0 + side * 390.0 : gate + side * 2.4;
        const auto aim = gate + along * (aerial ? 370.0 : 90.0);
        const double above = road.gradeAt(town::arcLength(road, gate)) - land.ground(eye);
        v.pos = {float(eye.x), aerial ? 790.0f : float(above + 2.0), float(eye.y)};
        v.target = {float(aim.x), 0.6f, float(aim.y)};
        return v;
    }
    return ridgeCountryView(v, land);
}

inline View countryLane(View v, const town::Plan& plan) {
    const auto& land = plan.island();
    const auto base = town::layoutAt(land.mainCentre() - land.beachDir() * 215000.0);
    for (int z = -4; z <= 4; ++z) {
        for (int x = -4; x <= 4; ++x) {
            const auto cell = base + glm::ivec2(x, z);
            if (town::settlementDistrict(plan, cell) != town::District::Rural) continue;
            const auto tile = plan.layout(cell);
            if (!tile || tile->plots.size() < 7) continue;
            if (std::string_view(v.name) == "county-village") {
                if (tile->plots.size() < 32 || !tile->hoods.front().village) continue;
                const auto p = tile->hoods.front().centre;
                v.pos = {float(p.x + 185.0), 175.0f, float(p.y - 185.0)};
                v.target = {float(p.x), 2.0f, float(p.y)};
                return v;
            }
            const auto& plot = tile->plots[tile->plots.size() / 2];
            const auto gate = plot.centre + plot.front * (0.5 * plot.size.y + plot.verge + 3.0);
            const auto eye = gate - plot.right() * 53.0;
            if (std::string_view(v.name)=="forest-flight") {
                const auto offset=glm::normalize(eye-gate);
                const auto camera=gate+offset*3050.0;
                v.pos={float(camera.x),820.f,float(camera.y)};
                v.target={float(gate.x),0.f,float(gate.y)};
                return v;
            }
            v.pos = {float(eye.x), 16.0f, float(eye.y)};
            v.target = {float(gate.x), 2.0f, float(gate.y)};
            return v;
        }
    }
    return ridgeCountryView(v, land);
}

}
