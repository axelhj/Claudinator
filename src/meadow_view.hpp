#pragma once

#include "views.hpp"
#include "gen/forest.hpp"

namespace views {

// Look diagonally down a grassy shore. Seek a visible treeline behind
// the open bank, leaving room for the lake on one side of the frame.
inline View meadowView(View v, const town::Plan& plan) {
    const auto& land = plan.island();
    double best = -1.;
    int lakes = 0;
    for (const auto& lake : land.ponds().all()) {
        if (lake.urban || lake.half.x < 180. || lake.surface < 9.f || lake.surface > 410.f) continue;
        if (++lakes > 32) break;
        for (int j = 0; j < 12; ++j) {
            const double a = j * .5235987755982988;
            const auto rim = [&](double t) { return lake.edge({std::cos(t), std::sin(t)}); };
            const auto p = rim(a);
            const auto along = glm::normalize(rim(a+.02) - rim(a-.02));
            const glm::dvec2 out(along.y,-along.x);
            const auto eye = p + out * 17.;
            const auto open = [&](glm::dvec2 q) { return gen::canopyAt(plan,q).opening > .94f; };
            if (!open(eye) || town::slopeAt(land,eye) > .16) continue;
            const double h = land.ground(eye);
            if (h < lake.surface || h > lake.surface + 4.) continue;
            for (double side : {1.,-1.}) {
                const auto aim = p + along * (side * 32.);
                if (std::abs(lake.bank(aim)) > 6. || !open(.5 * (eye + aim))) continue;
                const auto stand = aim + out * 87.;
                const double score = gen::forestDensity(plan,stand) + gen::forestDensity(plan,stand + out * 45.) +
                                     .42 * gen::forestDensity(plan,eye + out * 52.) + .1 * (h - lake.surface);
                if (score <= best) continue;
                best = score;
                v.pos = {float(eye.x), 3.8f, float(eye.y)};
                v.target = {float(aim.x), float(lake.surface + 1.6 - land.ground(aim)), float(aim.y)};
            }
        }
    }
    return best >= 0. ? v : ridgeCountryView(v,land);
}

} // namespace views
