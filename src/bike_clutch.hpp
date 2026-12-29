#pragma once
#include "vehicle.hpp"

namespace phys {
inline constexpr float kBikeFirst = 2.45f;
inline constexpr float kBikeDamping = .02f;
inline float bikeFinalDrive(gen::Model model) { return model == gen::Model::CruiserBike ? 4.25f : 5.1f; }
inline constexpr float kClutch = 40.f;
inline float bikeClutch(JPH::WheeledVehicleController& controller, const gen::CarSpec& spec, const DriveInput& in,
                 float speed, float forward, float steer, bool braking) {
    auto& engine=controller.GetEngine();
    const bool sport=spec.model==gen::Model::SuperBike;
    if (sport) engine.mAngularDamping=kBikeDamping;
    // A brake tap in a bend must not dump the free-revving engine
    // through the rear tyre. A slipper clutch decouples it on the brakes.
    if (braking) {
        controller.GetTransmission().mClutchStrength=.01f;
        return 0.f;
    }
    // Below the idle speed in first, an engaged clutch drives the rear
    // tyre even at zero throttle. Feed in clutch torque as the wheel catches up.
    // Match revs in the engaged gear on asphalt. Assuming first gear at
    // every upshift can spin the lightly loaded rear tyre in a bend.
    const float gear = controller.GetTransmission().GetCurrentRatio();
    const float ratio = (in.asphalt && gear>0.f ? gear : kBikeFirst) * bikeFinalDrive(spec.model);
    const float rpm=engine.GetCurrentRPM();
    const float slip = rpm * (glm::two_pi<float>() / 60.f) - speed * ratio / spec.wheelR;
    // During the 80 ms torque cut the unloaded engine used to hang near
    // redline. Bleed off the speed difference to the new gear before the
    // clutch bites. Leave the launch and downshifts alone.
    if (sport && in.asphalt && gear>0.f && gear<kBikeFirst && controller.GetTransmission().IsSwitchingGear()) {
        const float omega=rpm*(glm::two_pi<float>()/60.f);
        engine.mAngularDamping+=std::clamp(28.f*slip/std::max(omega,1.f),0.f,3.8f);
    }
    // Slip the clutch in first under a firm launch. Build revs before
    // transmitting all the requested torque, then couple as road speed rises.
    const float turn=speed*speed*std::abs(std::tan(steer*Vehicle::kMaxSteer))/(9.81f*spec.wheelbase);
    if (in.asphalt && !in.handbrake && !in.brake && in.throttle>.75f && gear>=kBikeFirst-.001f &&
        speed>=0.f && speed<30.f && turn<.2f && slip>0.f) {
        const float bite=glm::smoothstep(.06f,.27f,rpm/spec.maxRpm);
        const float launchG=sport ? 1.17f : .79f;
        const float target=spec.mass*9.81f*spec.wheelR/ratio*std::lerp(.32f,launchG,bite);
        const float torque=std::min(target,spec.torqueNm*forward);
        controller.GetTransmission().mClutchStrength=std::clamp(torque/slip,.01f,kClutch);
        const float revs=rpm/spec.maxRpm;
        const float hold=torque/spec.torqueNm+.10f+4.f*(.5f-revs);
        return std::min(forward,std::lerp(std::clamp(hold,0.f,1.f),forward,1.f-glm::smoothstep(0.f,50.f,slip)));
    }
    const float idle = controller.GetEngine().mMinRPM * (glm::two_pi<float>() / 60.f) * spec.wheelR / ratio;
    const float engage = glm::smoothstep(.88f * idle, 1.3f * idle, speed);
    const float launch = spec.mass * 9.81f * (in.asphalt ? .55f : .33f) * spec.wheelR / ratio;
    const float limit = std::lerp(launch, spec.torqueNm, engage);
    forward = std::min(forward, 1.13f * limit / spec.torqueNm);
    const float torque = std::min(forward * spec.torqueNm, limit);
    const bool engaging = in.throttle >= 0.f && (speed < idle || slip > 2.f);
    controller.GetTransmission().mClutchStrength = engaging
        ? std::clamp(torque / std::max(.01f, slip), .01f, kClutch) : kClutch;
    return forward;
}
}
