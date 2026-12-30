#pragma once

#include "gen/formula_stand.hpp"
#include "views.hpp"

namespace views {

// Verify real parking bays on the current map. Prefer the requested finish
// close to the camera origin, where the survey's float pose is most precise.
inline View formulaView(View v,const town::Plan& plan) {
    using M=gen::Model;
    const std::string_view name=v.name;
    const auto model=name=="formula-green" ? M::FormulaGreen : name=="formula-blue" ? M::FormulaBlue : M::FormulaRed;
    double best=1.e30;
    for (const auto& a:plan.airfields()) {
        if (a.military) continue;
        const auto p=gen::formula::stand(a);
        const auto score=glm::length(p)+(gen::formula::livery(plan.seed(),a)==model ? 0. : 1.e9);
        if (score>=best) continue;
        best=score;
        const auto at=[&](double forward,double sideways,double height) {
            const auto q=glm::dvec2(glm::vec2(p-forward*a.along+sideways*a.side));
            return glm::vec3(q.x,a.height+gen::kApronLift+height-plan.island().ground(q),q.y);
        };
        v.target=at(.08,0,.49);
        if (name=="formula-green") {
            v.pos=at(-4.3,3.8,1.93);
            v.target=at(-.1,0,.49);
            v.fov=35.f;
        } else if (name=="formula-blue") {
            v.pos=at(1.34,6.21,1.27);
            v.fov=31.f;
        } else if (name=="formula-seat") {
            v.pos=at(gen::formula::eye.z,0,gen::formula::eye.y);
            v.target=at(1.9,0,.565);
            v.fov=65.f;
        } else {
            v.pos=at(4.79,3.42,1.705);
            v.fov=34.f;
        }
    }
    return v;
}

}
