#pragma once

#include "views.hpp"

namespace views {
inline View archipelago(View v, const town::Plan& plan) {
    // The view system adds ground elevation, including the seabed depth.
    const auto at = [&](glm::dvec2 p,double level) {
        return glm::vec3(float(p.x),float(level-plan.island().ground(p)),float(p.y));
    };
    const auto name=std::string_view(v.name);
    const auto& docks=plan.island().islets().docks();
    if (name=="island-cliffs") {
        for (const auto& island : plan.island().islets().all()) {
            if (!island.cliffs() || island.half.y < 76.) continue;
            const auto p=island.centre+island.windward()*island.half.y;
            const auto eye=p+island.windward()*98.+island.axis*97.;
            if (plan.island().shore(eye)>-20.) continue;
            v.pos=at(eye,14.);
            v.target=at(p,15.);
            return v;
        }
    }
    if (name=="island-boathouse" || name=="island-concrete") {
        for (const auto& dock : docks) {
            if (name=="island-boathouse" ? !dock.boathouse() : !dock.concrete() || dock.boathouse()) continue;
            const glm::dvec2 side(dock.out.y,-dock.out.x);
            v.pos=at(dock.pier+dock.out*30.+side*10.,4.7);
            v.target=at(dock.pier+dock.out*7.,2.8);
            return v;
        }
    }
    if (!docks.empty() && (name=="island-chain" || name=="island-pier" || name=="island-homestead")) {
        const auto& dock=docks[docks.size()/2];
        const auto out=dock.out, side=glm::dvec2(out.y,-out.x);
        if (name=="island-chain") {
            const auto& islands=plan.island().islets().all();
            const auto nearest=std::min_element(islands.begin(),islands.end(),[&](const auto& a,const auto& b) {
                return glm::distance(a.centre,dock.house)<glm::distance(b.centre,dock.house);
            });
            if (nearest==islands.end()) return v;
            glm::dvec2 centre(0.);
            int count=0;
            for (const auto& island : islands) if (island.chain==nearest->chain) {
                centre+=island.centre;
                ++count;
            }
            centre/=double(count);
            const auto axis=nearest->axis;
            v.pos=at(centre+axis*1780.+glm::dvec2(axis.y,-axis.x)*680.,1040.);
            v.target=at(centre+axis*250.,2.);
        } else if (name=="island-pier") {
            v.pos=at(dock.pier+out*23.+side*10.,3.7);
            v.target=at(dock.pier+out*3.,1.35);
        } else {
            v.pos=at(dock.pier+out*32.-side*48.,19.);
            v.target=at(dock.pier-out*13.,2.);
        }
        return v;
    }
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
