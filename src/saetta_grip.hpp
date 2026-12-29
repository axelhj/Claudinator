#pragma once

#include <glm/glm.hpp>

namespace phys {

// The rear-biased V8 can overwhelm its driven tyres when manoeuvring
// under power. At road speed both axles gain bite, with a little more
// reserve at the rear above 90 km/h. These are tyre curve multipliers,
// before surface friction and the combined drive/cornering limit.
inline glm::vec2 saettaRoadGrip(float speed,float throttle,float steer) {
    const float power=glm::smoothstep(.75f,1.f,throttle);
    const float lock=glm::smoothstep(.48f,.9f,std::abs(steer));
    const float spin=power*lock*(1.f-glm::smoothstep(9.f,14.f,std::abs(speed)));
    const float sport=glm::smoothstep(12.f,24.f,speed);
    const float rear=.16f*glm::smoothstep(24.f,36.f,speed);
    return {1.f+.30f*sport,1.f+(.30f+rear)*sport-.54f*spin};
}
}
