#pragma once
#include "vehicle_draw.hpp"
#include <glm/gtc/matrix_transform.hpp>

namespace vehicle_lab {
// Lift about the axle so the tyre remains on the pavement. Capture each
// angle twice without changing the controls, rider, suspension or scenery.
template<class Capture>
bool wheelieStudy(VehicleDraw& bike,Capture capture) {
    const auto rest=bike.joints;
    const auto axle=glm::vec3(rest[3][3]);
    for (const float angle:{.39f,.71f}) {
        auto rise=glm::rotate(glm::translate(glm::mat4(1),axle),-angle,glm::vec3(1,0,0));
        rise=glm::translate(rise,-axle);
        for (std::size_t i=0;i<rest.size();++i) bike.joints[i]=rise*rest[i];
        if (!capture(bike,angle<.5f ? "low-before" : "high-before",115.f,false) ||
            !capture(bike,angle<.5f ? "low-raised" : "high-raised",115.f,true)) return false;
    }
    bike.joints=rest;
    return true;
}
}
