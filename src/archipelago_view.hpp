#pragma once

#include "views.hpp"

namespace views {
inline View archipelago(View v, const town::Plan& plan) {
    // The view system adds ground elevation, including the seabed depth.
    const auto at = [&](glm::dvec2 p,double level) {
        return glm::vec3(float(p.x),float(level-plan.island().ground(p)),float(p.y));
    };
    for (const auto& city : plan.towns()) {
        if (city.hoods < 3 || !plan.hoods().at(city.firstHood).archipelago) continue;
        if (std::string_view(v.name) == "island-marina") {
            const auto& h=plan.harbours().back();
            const auto eye=h.at(-104.,125.), focus=h.at(14.,13.);
            v.pos=at(eye,32.);
            v.target=at(focus,4.);
            return v;
        }
        const auto& a = plan.hoods()[city.firstHood];
        const auto& b = plan.hoods()[city.firstHood+1];
        const auto& c = plan.hoods()[city.firstHood+2];
        const auto out = glm::normalize(b.centre-a.centre);
        const auto along = glm::normalize(c.centre-b.centre);
        const bool quay = std::string_view(v.name) == "island-quay";
        const auto focus = quay ? a.centre+out*112. : (a.centre+c.centre)*.5+out*54.-along*64.;
        const auto eye = quay ? a.centre+out*229.-along*88. : focus+out*685.+along*566.;
        v.pos = at(eye,quay ? 24. : 515.);
        v.target = at(focus,quay ? 10. : 0.);
        return v;
    }
    return v;
}
}
