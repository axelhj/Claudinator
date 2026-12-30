#pragma once

#include "gen/aircraft.hpp"

#include <algorithm>
#include <cmath>

namespace phys::wing {

// Shared with the aerodynamic force model. Angles are in radians, speed
// in m/s. The zero-lift angle and fixed gear matter even in level flight.
inline constexpr float alpha0=.04f,liftAt=.16f,gearDrag=.15f,gravity=9.81f;
inline constexpr float idleDrag=1.55f,idleBrake=.073f;

inline float powerFactor(gen::Craft craft) { return gen::propPlane(craft) ? 1.f+gearDrag : 1.f; }

struct Controls { float roll,pitch,throttle; };

inline float levelThrottle(const gen::CraftSpec& s,float power,float ratio,float extra,float accel) {
    // At a given speed, both idle drag terms are quadratic in (1-throttle).
    // Solve the same thrust / drag balance the airframe will see, then
    // slew the throttle so taking over by hand keeps the last trim.
    const float top=power*s.accel;
    const float base=s.accel*ratio*ratio;
    const float coast=idleDrag*base+idleBrake*s.vMax*ratio;
    const float margin=top-base*(1.f+extra)-accel;
    if (margin<=0.f) return 1.f;
    return std::clamp(1.f-2.f*margin/(top+std::sqrt(top*top+4.f*coast*margin)),0.f,1.f);
}

// No position, velocity or attitude correction is applied to the body.
// The servo uses the same bank, pitch-rate and thrust inputs as the pilot.
inline Controls trim(gen::Craft craft,const gen::CraftSpec& spec,glm::vec3 velocity,
                     glm::vec3 nose,float bank,float heading,float heightError,
                     float targetSpeed,float gear,float throttle,float step) {
    const float speed=glm::length(velocity);
    const float horizontal=std::hypot(velocity.x,velocity.z);
    const float course=std::atan2(velocity.x,velocity.z);
    const float turn=std::remainder(heading-course,6.2831853f);
    const float desiredBank=std::clamp(-std::atan(.46f*turn*horizontal/gravity),-.52f,.52f);
    const float roll=std::clamp(2.15f*(desiredBank-bank)/spec.rollRate,-.84f,.84f);

    // Gently reacquire the height captured at engagement. As the aeroplane
    // slows or banks the wings need more incidence for the same lift.
    const float climb=std::clamp(.24f*heightError-.17f*velocity.y,-.11f*speed,.10f*speed);
    const float power=powerFactor(craft);
    const float ratio=spec.vTakeoff/speed;
    const float loading=liftAt*ratio*ratio;
    const float vertical=std::max(.65f,std::cos(bank));
    const float incidence=std::clamp((loading/vertical-alpha0)/
        (1.f+loading*throttle*power*spec.accel/gravity),-.12f,.20f);
    const float target=std::asin(climb/speed)+incidence*vertical;
    const float pitch=std::clamp(2.32f*(target-std::asin(std::clamp(nose.y,-1.f,1.f)))/spec.pitchRate,-.8f,.8f);

    // Reserve thrust to counter gravity while climbing. The physical speed
    // limit, stall model and drag from an extended undercarriage still apply.
    const float accel=.48f*(targetSpeed-speed)+gravity*velocity.y/speed;
    const float extra=4.f*incidence*incidence+gearDrag*gear;
    const float demand=levelThrottle(spec,power,speed/spec.vMax,extra,accel);
    return {roll,pitch,throttle+std::clamp(demand-throttle,-step*.65f,step*.65f)};
}

} // namespace phys::wing
