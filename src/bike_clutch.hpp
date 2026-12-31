#pragma once
#include "vehicle.hpp"

namespace phys {
inline constexpr float kBikeFirst = 2.45f;
inline constexpr float kLooseDriveGain = 1.18f;
inline constexpr float kBikeDamping = .02f;
inline float bikeFinalDrive(gen::Model model) { return model == gen::Model::CruiserBike ? 4.25f : 5.1f; }
inline constexpr float kClutch = 40.f;
inline bool sportLaunch(const gen::CarSpec& spec) {
    return spec.model==gen::Model::SuperBike || (spec.model==gen::Model::CafeBike && spec.maxRpm>=12000.f);
}
// Keep first, top and the final drives fixed. Spread the intermediate
// ratios farther apart on the lower-revving twins.
inline void bikeGearbox(JPH::WheeledVehicleControllerSettings& controller, const gen::CarSpec& spec) {
    controller.mEngine.mInertia = .046f;
    controller.mEngine.mAngularDamping = kBikeDamping;
    auto& box = controller.mTransmission;
    if (spec.model == gen::Model::CruiserBike) {
        box.mGearRatios = {kBikeFirst,1.65f,1.16f,1.f};
        box.mSwitchTime = .12f;
    } else if (!sportLaunch(spec)) {
        box.mGearRatios = {kBikeFirst,1.84f,1.47f,1.20f,1.f};
        box.mSwitchTime = .10f;
    } else {
        box.mGearRatios = {kBikeFirst,1.91f,1.57f,1.32f,1.13f,1.f};
        box.mSwitchTime = .08f;
    }
    box.mShiftUpRPM = .95f * spec.maxRpm;
    box.mShiftDownRPM = .47f * spec.maxRpm;
}

inline float bikeBrakePressure(float speed,float bank,float held) {
    const float lean=glm::smoothstep(.08f,.52f,std::abs(bank));
    const float quick=(1.f-lean)*(1.f-glm::smoothstep(25.f,39.f,speed));
    return std::min(1.f,.14f+.62f*quick+std::lerp(9.f,3.8f,lean)*held);
}

// Keep the crank synchronised with the selected gear as the slipper
// clutch limits back torque. Wheel RPM can be zero under a hard stop, so
// use rolling road speed instead. Blend through downshifts and open at idle.
inline void brakeOverrun(JPH::WheeledVehicleController& controller,const gen::CarSpec& spec,float speed) {
    auto& engine=controller.GetEngine();
    const float gear=controller.GetTransmission().GetCurrentRatio();
    if (gear<=0.f || speed<=0.f) return;
    const auto drive=controller.GetDifferentials().front().mDifferentialRatio;
    const float rolling=speed*drive*gear*(60.f/glm::two_pi<float>())/spec.wheelR;
    const float rpm=engine.GetCurrentRPM();
    const float target=std::clamp(rolling,engine.mMinRPM,.985f*spec.maxRpm);
    const float step=.036f*spec.maxRpm;
    engine.SetCurrentRPM(rpm+std::clamp(.27f*(target-rpm),-step,step));
}

inline void roadCarOverrun(JPH::WheeledVehicleController& controller,const gen::CarSpec& spec,float speed) {
    auto& box=controller.GetTransmission();
    if (speed>0.f && speed<1.f && box.GetCurrentGear()>1) box.Set(1,1.f);
    brakeOverrun(controller,spec,speed);
}

inline float bikeClutch(JPH::WheeledVehicleController& controller, const gen::CarSpec& spec, const DriveInput& in,
                 float speed, float forward, float steer, bool braking) {
    auto& engine=controller.GetEngine();
    const bool sport=spec.model==gen::Model::SuperBike;
    const bool quick=sportLaunch(spec);
    const bool cruiser=spec.model==gen::Model::CruiserBike;
    auto& box=controller.GetTransmission();
    engine.mAngularDamping = quick && braking && std::abs(speed)<8.f ? 3.2f : kBikeDamping;
    const bool start=quick && in.throttle>.75f && in.asphalt && speed>=-.1f && speed<8.f && !braking;
    const bool running=!sport && (speed>14.f || box.GetCurrentGear()>1);
    const float release=cruiser ? .2f : quick ? .085f : .135f;
    box.mClutchReleaseTime = start ? .055f : running ? release : .30f;
    if (quick) {
        engine.mInertia = start && engine.GetCurrentRPM()<3800.f ? .033f : .046f;
        if (start && box.GetCurrentGear()==0) {
            box.mClutchStrength=.01f;
            return forward;
        }
    }
    if (braking) {
        brakeOverrun(controller,spec,speed);
        box.mClutchStrength=.01f;
        return 0.f;
    }
    const float gear = box.GetCurrentRatio();
    const float ratio = (gear>0.f ? gear : kBikeFirst) * bikeFinalDrive(spec.model);
    const float rpm=engine.GetCurrentRPM();
    const float slip = rpm * (glm::two_pi<float>() / 60.f) - speed * ratio / spec.wheelR;
    if (gear>0.f && gear<kBikeFirst && box.IsSwitchingGear()) {
        const float omega=rpm*(glm::two_pi<float>()/60.f);
        const float rate=cruiser ? 19.f : quick ? 28.f : 24.f;
        engine.mAngularDamping+=std::clamp(rate*slip/std::max(omega,1.f),0.f,3.8f);
    }
    const float turn=speed*speed*std::abs(std::tan(steer*Vehicle::kMaxSteer))/(9.81f*spec.wheelbase);
    if (in.asphalt && !in.handbrake && !in.brake && in.throttle>.75f && gear>=kBikeFirst-.001f &&
        speed>=0.f && speed<30.f && turn<.2f && slip>0.f) {
        const float bite=quick ? glm::smoothstep(2900.f,4200.f,rpm)
                               : glm::smoothstep(.06f,.27f,rpm/spec.maxRpm);
        const float launchG=sport ? 1.17f : .79f;
        const float target=spec.mass*9.81f*spec.wheelR/ratio*std::lerp(quick ? .035f : .32f,launchG,bite);
        const float torque=std::min(target,spec.torqueNm*forward);
        box.mClutchStrength=std::clamp(torque/slip,.01f,kClutch);
        const float revs=rpm/spec.maxRpm;
        const float hold=torque/spec.torqueNm+.10f+4.f*(.5f-revs);
        return std::min(forward,std::lerp(std::clamp(hold,0.f,1.f),forward,1.f-glm::smoothstep(0.f,50.f,slip)));
    }
    const float idle = controller.GetEngine().mMinRPM * (glm::two_pi<float>() / 60.f) * spec.wheelR / ratio;
    const float engage = glm::smoothstep(.88f * idle, 1.3f * idle, speed);
    const float launch = spec.mass * 9.81f * (in.asphalt ? .55f : .33f*kLooseDriveGain) * spec.wheelR / ratio;
    const float limit = std::lerp(launch, spec.torqueNm, engage);
    forward = std::min(forward, 1.13f * limit / spec.torqueNm);
    const float torque = std::min(forward * spec.torqueNm, limit);
    const bool engaging = in.throttle >= 0.f && (speed < idle || slip > 2.f);
    box.mClutchStrength = engaging
        ? std::clamp(torque / std::max(.01f, slip), .01f, kClutch) : kClutch;
    return forward;
}
}
