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
    curve.AddPoint(0.0f, 0.0f);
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
    for (const auto [deg, grip] : kSlipCurve) {

        const float dryBite = paved_ ? 1.0f - glm::smoothstep(5.0f, 30.0f, deg) : 0.0f;
        curve.AddPoint(deg, std::lerp(loosePeak, pavedPeak, dryBite) * scale * grip);
    }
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
