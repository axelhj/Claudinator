#include "vehicle.hpp"

#include "vehicle_draw.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace phys {

namespace {

constexpr float kSuspensionMin = 0.05f, kSuspensionMax = 0.3f;  // m
constexpr float kRestLength = 0.23f;  // the spring's length under the car's weight (measured)
// Arcade stability: the centre of mass sits below the axles (a real car's is ~0.55 m up, so 2 g
// of tyre grip would lift it onto two wheels), and air presses the car down with speed squared
// (kDownforce g at 30 m/s) and falls faster off the ground, so it stays on the road through
// fast turns and only hops over humps (vehicle test). Stiffer anti-roll bars made it unstable.
// Tipped well over (rolling), the car takes a real centre of mass, so on its side it falls on
// over onto its roof instead of righting itself like a weeble (setTipped).
constexpr float kComHeight = 0.12f, kComTipped = 0.55f;  // m above the ground
constexpr float kDownforce = 0.8f;
constexpr float kAirGravity = 1.5f;  // extra g while no wheel touches

}  // namespace

Vehicle::Vehicle(World& world, const gen::CarSpec& spec, glm::vec3 pos, float yaw)
    : world_(world), spec_(spec) {
    // Body: a box from the wheel tops' height to the roof, centre of mass low.
    const float bottom = spec.wheelR, top = spec.half.y * 2.0f;
    const JPH::Vec3 half(spec.half.x, 0.5f * (top - bottom), spec.half.z);
    JPH::RefConst<JPH::Shape> box = new JPH::BoxShape(half, 0.05f);
    JPH::RefConst<JPH::Shape> placed =
        JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0.0f, 0.5f * (top + bottom), 0.0f),
                                            JPH::Quat::sIdentity(), box).Create().Get();
    const auto withCom = [&](float com) {
        return JPH::RefConst<JPH::Shape>(
            JPH::OffsetCenterOfMassShapeSettings(JPH::Vec3(0.0f, com - 0.5f * (top + bottom), 0.0f), placed).Create().Get());
    };
    shapes_ = {withCom(kComHeight), withCom(kComTipped)};
    JPH::BodyCreationSettings body(shapes_[0], JPH::RVec3(pos.x, pos.y, pos.z),
                                   JPH::Quat::sRotation(JPH::Vec3::sAxisY(), yaw),
                                   JPH::EMotionType::Dynamic, layers::kMoving);
    body.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    body.mMassPropertiesOverride.mMass = spec.mass;
    body.mUserData = tag::kCar;
    JPH::BodyInterface& bi = world.bodies();
    body_ = bi.CreateAndAddBody(body, JPH::EActivation::Activate);

    JPH::VehicleConstraintSettings vehicle;
    vehicle.mMaxPitchRollAngle = JPH::JPH_PI;  // no limit: a car can roll over (tripped, crashes)
    const float fz = spec.wheelbase * 0.5f;
    const JPH::Vec3 at[4] = {{spec.track, 0.0f, fz}, {-spec.track, 0.0f, fz},
                             {spec.track, 0.0f, -fz}, {-spec.track, 0.0f, -fz}};
    for (int i = 0; i < 4; ++i) {
        JPH::WheelSettingsWV* w = wheelSettings_[std::size_t(i)] = new JPH::WheelSettingsWV;
        w->mPosition = at[i] + JPH::Vec3(0.0f, spec.wheelR + kRestLength, 0.0f);
        w->mSuspensionMinLength = kSuspensionMin;
        w->mSuspensionMaxLength = kSuspensionMax;
        w->mSuspensionSpring.mFrequency = 1.6f;
        w->mSuspensionSpring.mDamping = 0.8f;
        w->mRadius = spec.wheelR;
        w->mWidth = 2.0f * spec.wheelHalfWidth;
        w->mMaxSteerAngle = i < 2 ? kMaxSteer : 0.0f;
        w->mMaxHandBrakeTorque = i < 2 ? 0.0f : 4000.0f;
        // Grippy, arcade tyres: Jolt grips with sqrt(tyre x ground friction), so these give
        // about 1.4 to 2.1 on the road (its defaults about 1). Side grip: setGrip.
        w->mLongitudinalFriction.Clear();
        for (const auto [slip, mu] : {std::pair{0.0f, 0.0f}, {0.06f, 2.6f}, {0.2f, 2.3f}, {1.0f, 1.8f}})
            w->mLongitudinalFriction.AddPoint(slip, mu);
        vehicle.mWheels.push_back(w);
        grip_[std::size_t(i)] = 0.0f;
        setGrip(i, 1.0f);
    }
    JPH::WheeledVehicleControllerSettings* controller = new JPH::WheeledVehicleControllerSettings;
    controller->mEngine.mMaxTorque = 0.75f * spec.mass;  // N m: 0-72 km/h in ~3.5 s (vehicle test)
    controller->mEngine.mMaxRPM = 7000.0f;
    controller->mTransmission.mClutchStrength = 40.0f;
    controller->mDifferentials.resize(2);  // four-wheel drive: power without wheelspin
    for (int d = 0; d < 2; ++d) {
        controller->mDifferentials[std::size_t(d)].mLeftWheel = 2 * d;
        controller->mDifferentials[std::size_t(d)].mRightWheel = 2 * d + 1;
        controller->mDifferentials[std::size_t(d)].mEngineTorqueRatio = 0.5f;
    }
    vehicle.mController = controller;
    vehicle.mAntiRollBars.resize(2);
    vehicle.mAntiRollBars[0].mLeftWheel = 0, vehicle.mAntiRollBars[0].mRightWheel = 1;
    vehicle.mAntiRollBars[1].mLeftWheel = 2, vehicle.mAntiRollBars[1].mRightWheel = 3;

    JPH::Body* b = world.system().GetBodyLockInterfaceNoLock().TryGetBody(body_);
    constraint_ = new JPH::VehicleConstraint(*b, vehicle);
    constraint_->SetVehicleCollisionTester(new JPH::VehicleCollisionTesterCastCylinder(layers::kWheel));
    world.system().AddConstraint(constraint_);
    world.system().AddStepListener(constraint_);
    prev_ = cur_ = read();
}

Vehicle::~Vehicle() {
    world_.system().RemoveStepListener(constraint_);
    world_.system().RemoveConstraint(constraint_);
    world_.bodies().RemoveBody(body_);
    world_.bodies().DestroyBody(body_);
}

Vehicle::Pose Vehicle::read() const {
    const JPH::BodyInterface& bi = world_.bodies();
    const JPH::RVec3 p = bi.GetPosition(body_);
    const JPH::Quat q = bi.GetRotation(body_);
    return {{float(p.GetX()), float(p.GetY()), float(p.GetZ())}, glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ())};
}

glm::vec3 Vehicle::velocity() const { return toGlm(world_.bodies().GetLinearVelocity(body_)); }

float Vehicle::forwardSpeed() const { return glm::dot(velocity(), cur_.rot * glm::vec3(0, 0, 1)); }

float Vehicle::heading() const {
    const glm::vec3 f = cur_.rot * glm::vec3(0, 0, 1);
    return std::atan2(f.x, -f.z);
}

int Vehicle::wheelsOnGround() const {
    int n = 0;
    for (JPH::uint i = 0; i < 4; ++i) n += constraint_->GetWheel(i)->HasContact() ? 1 : 0;
    return n;
}

void Vehicle::drive(const DriveInput& in, float dt) {
    const float speed = forwardSpeed();
    float forward = std::clamp(in.throttle, -1.0f, 1.0f), brake = 0.0f;
    if (forward * speed < 0.0f && std::abs(speed) > 1.0f) forward = 0.0f, brake = 1.0f;  // reversing: brake first
    // Steering eases toward the stick and narrows a little with speed.
    const float limit = 1.0f / (1.0f + std::abs(speed) * 0.025f);
    steer_ += (std::clamp(in.steer, -1.0f, 1.0f) * limit - steer_) * std::min(dt * 8.0f, 1.0f);
    auto* c = static_cast<JPH::WheeledVehicleController*>(constraint_->GetController());
    // Jolt steers right toward the car's -x (it faces +z); our input's right is the driver's.
    c->SetDriverInput(forward, steer_, brake, in.handbrake ? 1.0f : 0.0f);
    // Locking up: hard braking at speed for over kLockAfter s takes more and more side grip.
    braking_ = brake > 0.0f && std::abs(speed) > 3.0f ? braking_ + dt : 0.0f;
    const auto smooth = [](float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    };
    const float lock = smooth((braking_ - kLockAfter) / 1.5f), fast = smooth((std::abs(speed) - 38.0f) / 7.0f);
    const float front = 1.0f - 0.55f * lock, rear = 1.0f - lock * (0.2f + 0.6f * fast);
    for (int i = 0; i < 4; ++i) setGrip(i, i < 2 ? front : in.handbrake ? std::min(rear, 0.15f) : rear);
    load_ = std::abs(forward);
    if (forward != 0.0f || brake != 0.0f || in.steer != 0.0f || in.handbrake)
        world_.bodies().ActivateBody(body_);
}

float Vehicle::rpm() const {
    return static_cast<const JPH::WheeledVehicleController*>(constraint_->GetController())->GetEngine().GetCurrentRPM();
}

void Vehicle::afterStep() {
    prev_ = cur_;
    cur_ = read();
    trip();
    const float up = (cur_.rot * glm::vec3(0, 1, 0)).y;
    if (!tipped_ && up < 0.5f) setTipped(true);
    else if (tipped_ && up > 0.9f && wheelsOnGround() == 4) setTipped(false);
    // Downforce and the airborne pull for the next step (Jolt clears forces after each).
    const glm::vec3 v = velocity();
    const float push = kDownforce * 9.81f * spec_.mass * glm::dot(v, v) / (30.0f * 30.0f);
    const float fall = wheelsOnGround() == 0 ? kAirGravity * 9.81f * spec_.mass : 0.0f;
    if (fall > 0.0f) world_.bodies().AddForce(body_, JPH::Vec3(0.0f, -fall, 0.0f));
    if (push > 1.0f) world_.bodies().AddForce(body_, toJolt(cur_.rot * glm::vec3(0.0f, -push, 0.0f)));
}

glm::mat4 Vehicle::body(float alpha) const {
    const glm::vec3 p = glm::mix(prev_.pos, cur_.pos, alpha);
    const glm::quat q = glm::slerp(prev_.rot, cur_.rot, alpha);
    return glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(q);
}

std::array<glm::mat4, 4> Vehicle::wheels() const {
    std::array<glm::mat4, 4> out{};
    for (int i = 0; i < 4; ++i) {
        // Wheel mesh +x is its hub: outward, i.e. against Jolt's wheel right on the left side.
        const JPH::Mat44 m = constraint_->GetWheelLocalTransform(
            JPH::uint(i), i % 2 == 0 ? -JPH::Vec3::sAxisX() : JPH::Vec3::sAxisX(), JPH::Vec3::sAxisY());
        glm::mat4 g;
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) g[c][r] = m(JPH::uint(r), JPH::uint(c));
        out[std::size_t(i)] = g;
    }
    return out;
}

void Vehicle::wheelJoints(const glm::mat4& body, glm::mat4* out) const {
    const std::array<glm::mat4, 4> w = wheels();
    for (std::size_t i = 0; i < 4; ++i) {
        out[i] = body * w[i];
        if (flat_[i]) setFlat(out[i], spec_.wheelR * (1.0f - kFlatRadius), spec_.wheelR * kFlatRadius);
    }
}

int Vehicle::wheelOnRay(glm::vec3 from, glm::vec3 dir, float maxDist) const {
    const glm::mat4 b = body(1.0f);
    const std::array<glm::mat4, 4> w = wheels();
    int best = -1;
    float bestT = maxDist;
    for (int i = 0; i < 4; ++i) {
        const glm::vec3 c(b * w[std::size_t(i)][3]);
        const float t = glm::dot(c - from, dir);
        if (t < 0.0f || t > bestT) continue;
        if (glm::distance(from + dir * t, c) < spec_.wheelR) best = i, bestT = t;
    }
    return best;
}

// A kerb struck sideways: a wheel on the side the car slides towards is jolted up while the
// car slides fast. The wheels are rays and ride up onto it, so the trip is a roll spin about
// the long axis, top towards the slide, more the faster: from about 7 m/s across at the kerb
// it rolls over (sliding tyres grip, so a car that starts sliding at 12 m/s gets there).
void Vehicle::trip() {
    const glm::vec3 right = cur_.rot * glm::vec3(1, 0, 0), up = cur_.rot * glm::vec3(0, 1, 0);
    const float lateral = glm::dot(velocity(), right);
    tripped_ = std::max(tripped_ - World::kStep, 0.0f);
    for (int i = 0; i < 4; ++i) {
        const JPH::Wheel* w = constraint_->GetWheel(JPH::uint(i));
        const float length = w->HasContact() ? w->GetSuspensionLength() : kSuspensionMax;
        const float jolt = suspension_[std::size_t(i)] - length;
        suspension_[std::size_t(i)] = length;
        const float side = i % 2 == 0 ? 1.0f : -1.0f;  // wheels 0, 2 at +x (Jolt's left)
        if (jolt < 0.06f || side * lateral < kTripSpeed || tripped_ > 0.0f || up.y < 0.7f) continue;
        tripped_ = 1.0f;
        const float spin = std::min((std::abs(lateral) - kTripSpeed) * 1.1f + 1.5f, 10.0f);
        const glm::vec3 axis = glm::normalize(glm::cross(up, right * side));
        world_.bodies().AddLinearAndAngularVelocity(body_, toJolt(up * 1.0f), toJolt(axis * spin));
        ++trips_;
    }
}

void Vehicle::setTipped(bool tipped) {
    tipped_ = tipped;
    const JPH::Shape* shape = shapes_[tipped ? 1 : 0].GetPtr();
    world_.bodies().SetShape(body_, shape, false, JPH::EActivation::Activate);  // stays in place
    JPH::BodyLockWrite lock(world_.system().GetBodyLockInterface(), body_);
    if (!lock.Succeeded()) return;
    JPH::MassProperties m = shape->GetMassProperties();
    m.ScaleToMass(spec_.mass);
    lock.GetBody().GetMotionProperties()->SetMassProperties(JPH::EAllowedDOFs::All, m);
}

void Vehicle::setGrip(int wheel, float scale) {
    const std::size_t i = std::size_t(wheel);
    if (flat_[i] || std::abs(grip_[i] - scale) < 0.01f) return;
    grip_[i] = scale;
    // The rear grips a little more, so the tail stays behind the car in a fast turn.
    const float lateral = (wheel < 2 ? 4.6f : 7.0f) * scale;
    JPH::WheelSettingsWV& s = *wheelSettings_[i];
    s.mLateralFriction.Clear();
    for (const auto [deg, mu] : {std::pair{0.0f, 0.0f}, {3.0f, lateral}, {20.0f, lateral * 0.85f}})
        s.mLateralFriction.AddPoint(deg, mu);
}

void Vehicle::puncture(int wheel) {
    if (wheel < 0 || wheel > 3 || flat_[std::size_t(wheel)]) return;
    flat_[std::size_t(wheel)] = true;
    // The settings are this car's own (made per car above); Jolt reads them every step.
    JPH::WheelSettingsWV& s = *wheelSettings_[std::size_t(wheel)];
    s.mRadius = spec_.wheelR * kFlatRadius;
    s.mLongitudinalFriction.Clear();
    s.mLongitudinalFriction.AddPoint(0.0f, 0.0f);
    s.mLongitudinalFriction.AddPoint(0.1f, 0.5f);
    s.mLateralFriction.Clear();
    s.mLateralFriction.AddPoint(0.0f, 0.0f);
    s.mLateralFriction.AddPoint(5.0f, 0.5f);
    world_.bodies().ActivateBody(body_);
}

}  // namespace phys
