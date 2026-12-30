#pragma once

#include "vehicle.hpp"

namespace phys {

// Peak contact forces in units of normal load. These already include
// the bike's tyre gain in the material combination callback.
inline constexpr float kBikeGrip=1.20f;
inline constexpr float kBikeAsphalt=1.11f*kBikeGrip, kBikeLoose=.70f*kBikeGrip;
inline constexpr float kBikeDriveReserve=.20f;
inline constexpr float kBikeFrontBrake=.80f, kBikeRearBrake=.22f;

inline float bikeSteerGain(const DriveInput& in,gen::Model model,float speed) {
    return in.keys && in.asphalt && !in.handbrake && model==gen::Model::SuperBike
        ? 1.f+.05f*glm::smoothstep(25.f,36.f,speed) : 1.f;
}

struct BikeCorner {
    float maximum; // lateral g for the full steering range at this speed
    float taper;   // how far into the reduced-power half of that range
    float request; // taper at the requested lock before the bars respond
    float drive;   // share of longitudinal grip left on the friction ellipse
};

inline BikeCorner poweredCorner(const DriveInput& in,const gen::CarSpec& spec,float speed,float turn,float surface) {
    const float v=std::abs(speed), v2=v*v;
    constexpr float lock=Vehicle::kMaxSteer;
    const float wheelbase=spec.wheelbase;
    const float curvature=9.81f*wheelbase/std::max(9.f,v2);
    const float gain=bikeSteerGain(in,spec.model,speed);
    const float direct=std::min(.86f*lock,std::atan(curvature))*gain;
    const float banked=std::atan(curvature*gain);
    const float angle=in.keys ? std::lerp(direct,banked,glm::smoothstep(15.f/3.6f,30.f/3.6f,v))
                              : lock*roadSteeringLimit(v,wheelbase);
    const float available=(1.f-kBikeDriveReserve)*surface;
    const float maximum=std::min(available,v2*std::tan(angle)/(9.81f*wheelbase));
    const auto taper=[&](float g) { return glm::smoothstep(.5f,1.f,g/std::max(.001f,maximum)); };
    const float demand=v2*std::tan(angle*std::abs(in.steer))/(9.81f*wheelbase);
    const float side=std::min(turn,maximum)/surface;
    return {maximum,taper(turn),taper(demand),std::sqrt(std::max(0.f,1.f-side*side))};
}


// A rider can spend the drive reserve on a tighter line when rolling off.
// Give it back progressively above half lock. Small adjustments and the
// first 150 ms of a key press have the same gain on and off the throttle.
inline float bikeCornerInput(const DriveInput& in,float input,float range,float bank,bool braking,float release=1.f) {
    const float surface=in.asphalt ? kBikeAsphalt : kBikeLoose;
    const float powered=std::min(range,(1.f-kBikeDriveReserve)*surface);
    const float rolling=std::min(.94f*surface,range/(1.f-kBikeDriveReserve));
    const float free=braking ? 0.f : 1.f-std::clamp(in.throttle,0.f,1.f);
    const float use=glm::smoothstep(.5f,1.f,std::abs(input)/powered);
    const float base=std::min(std::abs(input),powered);
    return std::lerp(input,std::copysign(base+(rolling-powered)*free*use*release,input),bank);
}

// Brake with the bars in their current position. Squeezing the brake at
// maximum lean should open the line enough for the tyres to slow the bike.
inline float bikeCornerBrake(const DriveInput& in,const gen::CarSpec& spec,float speed,float steer) {
    const float side=speed*speed*std::abs(std::tan(steer*Vehicle::kMaxSteer))/(9.81f*spec.wheelbase);
    const float surface=in.asphalt ? kBikeAsphalt : kBikeLoose;
    const auto force=poweredCorner(in,spec,speed,side,surface);
    const float demand=std::lerp(force.drive,kBikeDriveReserve,force.taper);
    // Cap each contact independently of the front/rear split.
    const float bank=glm::smoothstep(15.f/3.6f,30.f/3.6f,speed);
    return std::lerp(2.f*kBikeGrip,demand*surface,bank*glm::smoothstep(.01f,.30f,side));
}

}
