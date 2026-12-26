#pragma once

#include "plan.hpp"
#include "daylight.hpp"

namespace town {

// The two continental masses are on opposite sides of the home coast.
// Blend the sky over open sea. City identity is fixed at the metro centre.
inline float mediterraneanSun(const Plan& plan,glm::dvec2 at) {
    if (!plan.frame().home()) return 0.f;
    const auto& land=plan.island();
    const double offshore=glm::dot(at-land.mainCentre(),land.beachDir());
    return float(glm::smoothstep(165000.,365000.,offshore));
}

inline dayclock::Light regionalLight(const Plan& plan,glm::dvec3 eye,double t) {
    auto light=dayclock::at(t);
    light.clearSun=mediterraneanSun(plan,{eye.x,eye.z})*(1.f-light.night);
    return light;
}

} // namespace town
