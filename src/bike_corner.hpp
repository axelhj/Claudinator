#pragma once

#include "vehicle.hpp"

namespace phys {

inline constexpr float kBikeGrip=1.20f;
inline constexpr float kBikeAsphalt=1.11f*kBikeGrip, kBikeLoose=.70f*kBikeGrip;
inline constexpr float kBikeDriveReserve=.40f, kBikeBrakeReserve=.60f;
inline constexpr float kBikeFrontBrake=.80f, kBikeRearBrake=.22f;

inline float bikeSteerGain(const DriveInput& in,gen::Model model,float speed) {
    return in.keys && in.asphalt && !in.handbrake && model==gen::Model::SuperBike
        ? 1.f+.05f*glm::smoothstep(25.f,36.f,speed) : 1.f;
}

struct BikeCorner {
    float maximum; // lateral g for the full steering range at this speed
    float taper;   // how far into the reduced-power half of that range
    float request; // taper at the requested lock before the bars respond
    float drive;   // remaining share of longitudinal grip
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
    const float fine=std::min(.5f*gain,.75f*maximum);
    const auto taper=[&](float g) { return glm::smoothstep(fine,std::max(.001f,maximum),g); };
    const float demand=v2*std::tan(angle*std::abs(in.steer))/(9.81f*wheelbase);
    const float side=std::clamp(turn/surface,0.f,1.f);
    return {maximum,taper(turn),taper(demand),1.f-side};
}


inline float bikeCornerInput(const DriveInput& in,float input,float range,float bank,bool braking,float release=1.f) {
    const float surface=in.asphalt ? kBikeAsphalt : kBikeLoose;
    const float rolling=std::min((in.asphalt ? .95f : .94f)*surface,1.25f*range);
    const float demand=std::abs(input);
    const float powered=(1.f-kBikeDriveReserve)*surface;
    const float fine=.5f*std::min(range,rolling);
    const float use=std::clamp((demand-fine)/(range-fine),0.f,1.f);
    const float coast=std::min(rolling,demand+(rolling-range)*glm::smoothstep(0.f,1.f,use)*release);
    const float effort=std::clamp(in.throttle,0.f,1.f);
    const float drive=demand+(powered-range)*use;
    const float side=braking ? std::min(demand,(1.f-kBikeBrakeReserve)*surface)
                             : std::lerp(coast,drive,effort);
    return std::lerp(input,std::copysign(side,input),bank);
}

inline float bikeCornerBrake(const DriveInput& in,const gen::CarSpec& spec,float speed,float steer) {
    const float side=speed*speed*std::abs(std::tan(steer*Vehicle::kMaxSteer))/(9.81f*spec.wheelbase);
    const float surface=in.asphalt ? kBikeAsphalt : kBikeLoose;
    // Follow the actual bars as the rider stands the bike up. Applying
    // the final brake share immediately would overload a fully banked tyre.
    const float remaining=std::max(0.f,surface-side);
    const float bank=glm::smoothstep(15.f/3.6f,30.f/3.6f,speed);
    return std::lerp(2.f*kBikeGrip,remaining,bank*glm::smoothstep(.01f,.30f,side));
}

}
