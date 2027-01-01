#pragma once

#include "bike_clutch.hpp"
#include "cart_drive.hpp"
#include "saetta_grip.hpp"

namespace phys {

inline constexpr float kFormulaWheelInertia=1.12f;

inline void formulaWheel(JPH::WheelSettingsWV& w) {
    w.mSuspensionMinLength=.062f;
    w.mSuspensionMaxLength=.18f;
    w.mPosition.SetY(w.mRadius+.162f);
    w.mSuspensionSpring.mFrequency=4.5f;
    w.mSuspensionSpring.mDamping=.86f;
    w.mInertia=kFormulaWheelInertia;
    w.mAngularDamping=.015f;
}

inline constexpr float kFormulaDrive=4.45f;
// Removing the front differential also decouples the limited-slip
// centre drive. A zero front torque share alone still couples the axles.
inline void driveAxles(auto& axles,const gen::CarSpec& spec,bool burnout) {
    const bool bike=gen::isBike(spec.model), cart=gen::isCart(spec.model);
    const bool formula=gen::isFormula(spec.model), v8=gen::isSaetta(spec.model);
    const int first = burnout || cart || formula || spec.model==gen::Model::SuperBike ? 1 : 0;
    axles.resize(2-first);
    for (int d = first; d < 2; ++d) {
        auto& diff = axles[std::size_t(d-first)];
        if (bike) diff.mDifferentialRatio = bikeFinalDrive(spec.model);
        if (cart) diff.mDifferentialRatio = cartDriveRatio(spec);
        if (formula) diff.mDifferentialRatio = kFormulaDrive;
        if (spec.model==gen::Model::WheelLoader) diff.mDifferentialRatio=19.2f;
        diff.mLeftWheel = 2*d;
        diff.mRightWheel = 2*d+1;
        diff.mEngineTorqueRatio = (burnout || bike || cart || formula) ? float(d) : v8 ? (d ? .72f : .28f) : .5f;
    }
}

inline void formulaTransmission(JPH::WheeledVehicleControllerSettings& c) {
    auto& engine=c.mEngine;
    engine.mMinRPM=2800.f;
    engine.mInertia=.083f;
    engine.mAngularDamping=.023f;
    auto& curve=engine.mNormalizedTorque;
    curve.Clear();
    curve.AddPoint(0.f,.37f);
    curve.AddPoint(.28f,.61f);
    curve.AddPoint(.52f,.82f);
    curve.AddPoint(.77f,1.f);
    curve.AddPoint(.91f,.92f);
    curve.AddPoint(1.f,.72f);
    auto& box=c.mTransmission;
    box.mGearRatios={3.1f,2.52f,2.074f,1.759f,1.508f,1.305f,1.135f,1.f};
    box.mReverseGearRatios={-7.f};
    box.mShiftUpRPM=12800.f;
    box.mShiftDownRPM=7300.f;
    box.mSwitchTime=.04f;
    box.mClutchReleaseTime=.055f;
}

inline float formulaThrottle(JPH::WheeledVehicleController& c,const gen::CarSpec& spec,float speed,float pedal) {
    auto& box=c.GetTransmission();
    const float ratio=box.GetCurrentRatio()*kFormulaDrive;
    if (pedal<=0.f || ratio<=0.f || speed<-.08f) return pedal;
    auto& engine=c.GetEngine();
    const float radius=spec.wheelR;
    const float rpm=engine.GetCurrentRPM();
    const float omega=rpm*(glm::two_pi<float>()/60.f);
    const float rolling=std::max(0.f,speed)*ratio/radius;
    const float load=spec.mass*9.81f+roadDownforce(spec,speed);
    const float pull=std::lerp(1.055f,1.20f,glm::smoothstep(18.f,27.f,speed));
    const float torque=pull*load*radius/ratio;
    const float available=spec.torqueNm*engine.mNormalizedTorque.GetValue(rpm/spec.maxRpm);
    const float inertia=(4.f*kFormulaWheelInertia+engine.mInertia*ratio*ratio)/(spec.mass*radius*radius);
    const float limit=torque*(1.f+inertia)/available;
    const float correction=std::clamp(.004f*(rolling*1.04f-omega),-.47f,0.f);
    const float gas=limit+correction;
    if (box.GetCurrentGear()!=1 || speed>22.f || omega<=rolling)
        return std::min(pedal,std::max(.03f,gas));
    const float bite=glm::smoothstep(3100.f,5400.f,rpm);
    const float clutch=std::min(torque,available*pedal)*(.09f+.94f*bite)/(omega-rolling);
    box.mClutchStrength=std::clamp(clutch,.01f,kClutch);
    const float target=torque/available+.002f*(680.f-omega);
    return std::min(pedal,glm::clamp(std::max(gas,target),.03f,1.f));
}

inline void roadTransmission(JPH::WheeledVehicleControllerSettings* controller,const gen::CarSpec& spec) {
    if (gen::isFormula(spec.model)) return formulaTransmission(*controller);
    if (spec.model==gen::Model::WheelLoader) {
        // Four low ranges and reduction hubs on both axles. Full engine
        // speed in the transport gear gives 42 km/h on the 1.8 m tyres.
        controller->mEngine.mMinRPM=720.f;
        controller->mEngine.mInertia=1.28f;
        auto& box=controller->mTransmission;
        box.mGearRatios={3.85f,2.38f,1.52f,1.f};
        box.mReverseGearRatios={-3.1f};
        box.mShiftUpRPM=2160.f;
        box.mShiftDownRPM=1080.f;
        box.mSwitchTime=.15f;
    }
    if (gen::isSaetta(spec.model)) {
        auto& curve = controller->mEngine.mNormalizedTorque;
        curve.Clear();
        curve.AddPoint(0.f,.44f);
        curve.AddPoint(.40f,.81f);
        curve.AddPoint(.675f,1.f);
        curve.AddPoint(kV8PeakRpm/spec.maxRpm,kV8PeakTorqueAtPower/spec.torqueNm);
        curve.AddPoint(1.f,.78f);
        auto& box = controller->mTransmission;
        box.mGearRatios = {3.27f,2.16f,1.65f,1.32f,1.08f,.919f,.795f};
        box.mShiftUpRPM = 7650.f;
        box.mShiftDownRPM = 3100.f;
        box.mSwitchTime = .085f;
    } else if (spec.broadTorque) {
        auto& curve = controller->mEngine.mNormalizedTorque;
        curve.Clear();
        curve.AddPoint(0.0f, .8f);
        curve.AddPoint(.33f, .9f);
        curve.AddPoint(.55f, 1.0f);
        curve.AddPoint(.85f, 1.0f);
        curve.AddPoint(1.0f, .9f);
    }
}

}
