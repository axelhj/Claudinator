#include "vehicle.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace phys {

namespace {


constexpr float kDryGrip = 2.45f;
constexpr float kLooseGrip = 1.8f;
constexpr float kFlatGrip = 0.5f;
constexpr std::pair<float, float> kSlipCurve[] = {
    {0.0f, 0.0f}, {5.0f, 1.0f}, {12.0f, 0.8f}, {30.0f, 0.55f}, {90.0f, 0.5f}
};

}

void Vehicle::configureTireFriction() {
    constraint_->SetCombineFriction([this](JPH::uint wheel, float& longitudinal, float& lateral,
                                          const JPH::Body& ground, const JPH::SubShapeID&) {
        if (gen::isBike(spec_.model) && !flat_[wheel]) {
            // bikeGrip already budgets the lateral force against measured drive/brake impulse.
            const float surface=ground.GetFriction();
            longitudinal=std::sqrt(longitudinal*surface)*(paved_ ? 1.f : .66f);
            lateral=std::sqrt(lateral*surface*grip_[wheel])*(paved_ ? 1.f : .633f);
            return;
        }
        const float budget = flat_[wheel] ? kFlatGrip : paved_ ? kDryGrip : kLooseGrip;


        const float scale = std::sqrt(ground.GetFriction() / std::max(1.0f, (longitudinal + lateral) / budget));
        longitudinal = std::sqrt(longitudinal) * scale;
        lateral = std::sqrt(lateral) * scale;
    });
}

void Vehicle::setLongitudinalGrip(int wheel) {
    if (flat_[wheel]) return;
    auto& curve = wheelSettings_[wheel]->mLongitudinalFriction;
    curve.Clear();
    // A rolling contact must transmit torque even at zero slip. Dropping
    // to zero each time the wheel catches up causes wheelspin every other
    // tick and prevents the automatic transmission from shifting up.
    curve.AddPoint(0.0f, gen::isBike(spec_.model) ? 1.65f : 0.f);
    curve.AddPoint(0.08f, serviceBrake_ ? kDryGrip : 1.8f);
    curve.AddPoint(0.25f, serviceBrake_ ? 2.05f : 1.4f);
    curve.AddPoint(1.0f, serviceBrake_ ? 1.8f : 1.0f);
}

void Vehicle::setGrip(int wheel, float scale, bool surfaceChanged) {
    if (flat_[wheel] || (!surfaceChanged && std::abs(grip_[wheel] - scale) < 0.01f)) return;
    grip_[wheel] = scale;
    const float loosePeak = wheel < 2 ? 1.63f : 1.65f;
    const float pavedPeak = wheel < 2 ? 2.42f : kDryGrip;
    auto& curve = wheelSettings_[wheel]->mLateralFriction;
    curve.Clear();
    if (gen::isBike(spec_.model)) {
        constexpr float peak = 1.54f;
        curve.AddPoint(0.f,peak);
        curve.AddPoint(3.f,peak);
        curve.AddPoint(10.f,.58f*peak);
        curve.AddPoint(35.f,.35f*peak);
        return;
    }
    for (const auto [deg, grip] : kSlipCurve) {

        const float dryBite = paved_ ? 1.0f - glm::smoothstep(5.0f, 30.0f, deg) : 0.0f;
        curve.AddPoint(deg, std::lerp(loosePeak, pavedPeak, dryBite) * scale * grip);
    }
}

float Vehicle::bikeWheelspin() const {
    // Each rear contact represents half of one tyre.
    float tread = 0.f;
    for (int i : {2, 3}) {
        const auto* wheel = constraint_->GetWheel(i);
        if (wheel->HasContact()) tread = std::max(tread, std::abs(wheel->GetAngularVelocity()) * spec_.wheelR);
    }
    return std::max(0.f, tread - std::abs(forwardSpeed()));
}

float Vehicle::bikeGrip(const DriveInput& in, float speed, float dt, float throttle) {
    // Use rear contact velocity, including yaw, so a tight turn with a
    // rolling rear tyre is distinct from the tail stepping out.
    const float v=glm::length(velocity());
    const auto rear=rollingAngle(speed,2);
    const float slip=std::abs(rear.value_or(0.f));
    if (rear && v>5.f && slip>.055f && v*std::sin(slip)>1.f)
        rider_.slide=std::min(1.f,rider_.slide+dt*7.f);
    else if (v<4.f || (rear && slip<.028f && !in.handbrake && std::abs(in.throttle)<.45f))
        rider_.slide=std::max(0.f,rider_.slide-dt*(v<4.f ? 4.f : .8f));

    // A brief rear twitch can be caught. Sustained sideways travel with
    // the rear sliding at road speed takes the rider off the saddle.
    const bool sideways = v>8.f && rear && rider_.slide>.7f && v*std::sin(slip)>2.7f;
    rider_.unbalanced = std::clamp(rider_.unbalanced+(sideways ? dt : -2.f*dt),0.f,.5f);

    // Each axle shares a friction circle. A slide loses much of the rear
    // cornering force until the tyre is pointed along the road again.
    float rearEffort = 0.f;
    for (int axle : {0,2}) {
        float drive=0,load=0;
        for (int i=axle;i<axle+2;++i) {
            const auto* wheel=constraint_->GetWheel(i);
            if (!wheel->HasContact()) continue;
            drive+=std::abs(wheel->GetLongitudinalLambda());
            load+=std::max(0.f,wheel->GetSuspensionLambda());
        }
        const float effort=drive/std::max(.01f,load*(in.asphalt ? 1.11f : .70f));
        if (axle == 2) rearEffort = effort;
        float grip=std::max(.06f,1.f-effort*effort);
        // Once broadside, both tyres slide. Keeping the front hooked up
        // while the rear is sliding would turn the bike into a pivot.
        if (axle==2) grip*=in.handbrake ? .02f : 1.f-.76f*rider_.slide;
        else grip*=1.f-.64f*rider_.slide*rider_.slide;
        grip_[axle]=grip_[axle+1]=grip;
    }

    // Roll on progressively, holding back some of the friction circle for
    // cornering. React to measured axle load so both trims and loose surfaces
    // work without a speed cap or artificially increasing tyre friction.
    if (throttle <= 0.f || in.handbrake || in.brake || flat_[2]) return throttle;
    const float turn = speed * speed * std::abs(std::tan(steer_ * kMaxSteer)) / (9.81f * spec_.wheelbase);
    const float budget = (in.asphalt ? .94f : .8f) - .42f * glm::smoothstep(.2f, .95f, turn);
    const float spin = bikeWheelspin();
    const float rate = 3.5f * (budget - rearEffort) - 4.f * glm::smoothstep(.10f, .75f, spin);
    return std::clamp(load_ + dt * std::clamp(rate, -8.f, 4.f), 0.f, throttle);
}

void Vehicle::puncture(int wheel) {
    if (wheel < 0 || wheel > 3 || flat_[std::size_t(wheel)]) return;
    flat_[std::size_t(wheel)] = true;
    if (gen::isBike(spec_.model)) puncture(wheel ^ 1); // Both contacts support the same tyre.

    JPH::WheelSettingsWV& s = *wheelSettings_[std::size_t(wheel)];
    s.mRadius = spec_.wheelR * kFlatRadius;
    // Opposite flats otherwise rock between two diagonal contact pairs.
    // Share that diagonal height difference across both suspension mounts.
    const float sag = (spec_.wheelR - s.mRadius) * (wheel==0 || wheel==3 ? 1.f : -1.f);
    for (int i=0; i<4; ++i) {
        auto& mount = wheelSettings_[i]->mPosition;
        const float side = i==0 || i==3 ? -1.f : 1.f;
        mount.SetY(mount.GetY() + side * sag * .25f);
    }
    s.mLongitudinalFriction.Clear();
    s.mLongitudinalFriction.AddPoint(0.0f, 0.0f);
    s.mLongitudinalFriction.AddPoint(0.1f, kFlatGrip);
    s.mLateralFriction.Clear();
    s.mLateralFriction.AddPoint(0.0f, 0.0f);
    s.mLateralFriction.AddPoint(5.0f, kFlatGrip);
    world_.bodies().ActivateBody(body_);
}

}
