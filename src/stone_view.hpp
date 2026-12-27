#pragma once

#include "gen/cell.hpp"
#include "views.hpp"

#include <algorithm>
#include <cmath>

namespace views {

inline View stoneQuarter(View view, const town::Plan& plan) {
    for (const auto& city : plan.metro().metros()) {
        const auto tile = plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        int best = 0;
        for (const auto& plot : tile->plots) {
            if (plot.hood <= 0) continue;
            const auto& hood = tile->hoods[plot.hood];
            if (!hood.oldTown || hood.mediterranean || glm::distance(hood.centre, plot.centre) > 176.) continue;
            const auto cell = grid::cellAt(plot.centre.x, plot.centre.y);
            const auto homes = gen::planCell(plan, cell);
            const auto id = -int(&plot - tile->plots.data()) - 2;
            if (std::none_of(homes.begin(), homes.end(), [id](const auto& p) {
                return p.plot == id && p.stone != gen::StoneHouse::None;
            })) continue;
            for (const double sign : {-1., 1.}) {
                const auto along = plot.right() * sign;
                const auto curb = plot.centre + plot.front * (plot.size.y * .5 + plot.verge);
                int score = glm::dot(plot.front, glm::dvec2(.45, .3)) > .1 ? 2 : 1;
                for (const auto& other : tile->plots) {
                    const auto d = other.centre + other.front * (other.size.y * .5 + other.verge) - curb;
                    const auto ahead = glm::dot(d, along);
                    if (ahead < 1. || ahead > 65. || std::abs(glm::dot(d, plot.front)) > 12.) continue;
                    if (glm::dot(other.front, plot.front) > .99) score += 2;
                    if (glm::dot(other.front, plot.front) < -.99) ++score;
                }
                if (score <= best) continue;
                best = score;
                const auto eye = curb + plot.front * 5.3 - along * 3.;
                const auto at = eye + along * 22. - plot.front * 4.8;
                view.pos = glm::vec3(eye.x, 2.45f, eye.y);
                view.target = glm::vec3(at.x, 6.8f, at.y);
                view.fov = 74.f;
            }
        }
        if (best) return view;
    }
    return view;
}

}
