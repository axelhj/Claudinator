#pragma once

#include "vehicle.hpp"
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace phys {

inline bool fastCar(const gen::CarSpec& spec) {
    return gen::isSaetta(spec.model) || gen::isFormula(spec.model);
}

inline float roadDownforce(const gen::CarSpec& spec,float speed) {
    // Scale the base 1.05 m² negative lift area to the full-width open
    // wheel wings and floor. About 23 kN presses the racer down at 100 m/s.
    const float area=gen::isFormula(spec.model) ? 3.6f : spec.model==gen::Model::SaettaSport ? 1.3f : 1.f;
    return wingLoad(speed)*area;
}

inline bool roadCar(gen::Model model) {
    return gen::isCar(model) && !gen::isBike(model) && !gen::isCart(model) && model!=gen::Model::Semi;
}

// Stronger road-speed braking with the wheels straight. Reserve grip
// for cornering and let the existing downforce take over at speed.
inline float saettaBrakeGrip(float speed,float steer) {
    const float slow=1.f-glm::smoothstep(27.f,42.f,std::abs(speed));
    return 1.f+.20f*slow*(1.f-glm::smoothstep(.02f,.22f,std::abs(steer)));
}

struct RoadGrip {
    float front, rear, drive=1.f;
};

// The rear-biased V8 can overwhelm its driven tyres when manoeuvring
// under power. At road speed both axles gain bite, with a little more
// reserve at the rear above 90 km/h. These are tyre curve multipliers,
// before surface friction and the combined drive/cornering limit.
inline RoadGrip saettaRoadGrip(float speed,float throttle,float steer,float lateral) {
    const float power=glm::smoothstep(.75f,1.f,throttle);
    const float lock=glm::smoothstep(.48f,.9f,std::abs(steer));
    const float spin=power*lock*(1.f-glm::smoothstep(9.f,14.f,std::abs(speed)));
    const float sport=glm::smoothstep(12.f,24.f,speed);
    const float rear=.16f*glm::smoothstep(24.f,36.f,speed);
    // At low speed and full lock, wheelspin consumes the available
    // drive grip. As the rear swings out, recover some lateral bite
    // so the car circles the front tyres instead of skidding backwards.
    const float slide=std::abs(lateral)/std::max(1.f,std::abs(speed));
    const float bite=2.f*glm::smoothstep(.35f,.86f,slide)-.95f;
    return {1.f+.30f*sport,1.f+(.30f+rear)*sport+bite*spin,1.f-.5f*spin};
}
}
