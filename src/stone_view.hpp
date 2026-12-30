#pragma once

#include "gen/cell.hpp"
#include "views.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace views {

inline View stoneQuarter(View view, const town::Plan& plan) {
    const std::string_view name(view.name);
    const bool door=name=="stone-door",corner=name=="stone-corner",roofs=name=="stone-roofs";
    const bool limestone=name=="stone-limestone",shop=name=="stone-shop";
    for (const auto& city : plan.metro().metros()) {
        const auto tile = plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        int best = 0;
        for (const auto& plot : tile->plots) {
            if (plot.hood <= 0) continue;
            const auto& hood = tile->hoods[plot.hood];
            if (!hood.oldTown || hood.mediterranean || glm::distance(hood.centre, plot.centre) > 176.) continue;
            if (limestone && !(rng::hash(plan.seed(),int(hood.centre.x),int(hood.centre.y))&1u)) continue;
            const auto cell = grid::cellAt(plot.centre.x, plot.centre.y);
            const auto homes = gen::planCell(plan, cell);
            const auto id = -int(&plot - tile->plots.data()) - 2;
            const auto home=std::find_if(homes.begin(),homes.end(),[id](const auto& p) {
                return p.plot == id && p.stone != gen::StoneHouse::None;
            });
            if (home==homes.end() || (limestone && home->stone!=gen::StoneHouse::Limestone)) continue;
            if (shop && !home->model().office.shops) continue;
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
                if (corner && !(home->partyWalls & (1u << (sign>0 ? 3 : 1)))) score+=24;
                if (door && home->entry.count>=2) score+=6;
                if (roofs && home->stone==gen::StoneHouse::Limestone) score+=5;
                if (limestone || shop) {
                    const double light=glm::dot(plot.front,glm::dvec2(.45,.3));
                    score+=int((light+.54)*18.)+(home->partyWalls ? 5 : 0);
                }
                if (score <= best) continue;
                best = score;
                if (door || corner || roofs || limestone || shop) {
                    const auto front=plot.front;
                    const auto origin=grid::cellOrigin(cell)+glm::dvec2(home->centre);
                    const auto face=origin+front*double(home->footprint.max.y);
                    const auto point=[&](glm::dvec2 xz,double height) {
                        return glm::vec3(xz.x,home->base+height-plan.island().ground(xz),xz.y);
                    };
                    if (shop) {
                        const auto entry=face+plot.right()*double(home->entry.start.x);
                        view.pos=point(entry+front*6.14+plot.right()*4.25,1.56);
                        view.target=point(entry-plot.right()*.31,2.52);
                        view.fov=61.f;
                    } else if (door) {
                        const auto entry=face+plot.right()*double(home->entry.start.x);
                        view.pos=point(entry+front*5.76-along*1.42,1.52);
                        view.target=point(entry+along*.35,1.85);
                        view.fov=66.f;
                    } else if (limestone) {
                        view.pos=point(face+front*9.52-along*6.4,5.36);
                        view.target=point(face+along*3.65,6.17);
                        view.fov=64.f;
                    } else if (corner) {
                        const double half=.5*home->footprint.size().x;
                        view.pos=point(face+front*8.15-along*(half+4.4),2.6);
                        view.target=point(face-front*1.15+along*1.75,6.8);
                        view.fov=65.f;
                    } else {
                        view.pos=point(face+front*10.-along*8.,23.4);
                        view.target=point(face-front*6.+along*7.,13.1);
                        view.fov=56.f;
                    }
                    continue;
                }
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
