#pragma once

#include "vehicle.hpp"

namespace phys {

// Small wheels need less rotational inertia, and the kart's very short
// travel keeps its floor pan clear of the track under braking.
inline void cartWheel(JPH::WheelSettingsWV& wheel,bool kart) {
    wheel.mSuspensionMinLength=.065f;
    wheel.mSuspensionMaxLength=kart ? .16f : .19f;
    wheel.mPosition.SetY(wheel.mRadius+.14f);
    wheel.mSuspensionSpring.mFrequency=kart ? 3.5f : 2.25f;
    wheel.mInertia=kart ? .047f : .16f;
    wheel.mAngularDamping=.012f;
}

inline float cartDriveRatio(const gen::CarSpec& spec) {
    const float limit=spec.model==gen::Model::GoKart ? 72.f : 32.f;
    return spec.maxRpm*(2.f*JPH::JPH_PI/60.f)*spec.wheelR*3.6f/limit;
}

inline void cartDrive(JPH::WheeledVehicleControllerSettings& c,bool kart) {
    // Centrifugal clutch and chain drive on the kart. The electric motor
    // starts from rest and delivers its peak torque before field weakening.
    auto& motor=c.mEngine;
    motor.mInertia=kart ? .026f : .035f;
    motor.mMinRPM=kart ? 1450.f : 1.f;
    motor.mAngularDamping=kart ? .008f : .009f;
    auto& curve=motor.mNormalizedTorque;
    curve.Clear();
    curve.AddPoint(0.f,kart ? .53f : 1.f);
    curve.AddPoint(.32f,kart ? .8f : 1.f);
    curve.AddPoint(.67f,kart ? 1.f : .53f);
    curve.AddPoint(.96f,kart ? .79f : .36f);
    curve.AddPoint(1.f,0.f);
    auto& box=c.mTransmission;
    box.mGearRatios={1.f};
    box.mReverseGearRatios={kart ? -3.2f : -1.6f};
    box.mShiftUpRPM=.98f*motor.mMaxRPM;
    box.mShiftDownRPM=.30f*motor.mMaxRPM;
    box.mSwitchTime=.11f;
    box.mClutchReleaseTime=kart ? .18f : .045f;
}

}
