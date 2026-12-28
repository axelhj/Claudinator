#include "vehicle.hpp"

#include "vehicle_draw.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <utility>

namespace phys {

namespace {

constexpr float kBikeFirst = 2.45f;
float bikeFinalDrive(gen::Model model) { return model == gen::Model::CruiserBike ? 4.25f : 5.1f; }
constexpr float kClutch = 40.f;
float bikeClutch(JPH::WheeledVehicleController& controller, const gen::CarSpec& spec, const DriveInput& in,
                 float speed, float forward) {
    // Below the idle speed in first, an engaged clutch drives the rear
    // tyre even at zero throttle. Feed in clutch torque as the wheel catches up.
    // Match revs in the engaged gear on asphalt. Assuming first gear at
    // every upshift can spin the lightly loaded rear tyre in a bend.
    const float gear = controller.GetTransmission().GetCurrentRatio();
    const float ratio = (in.asphalt && gear>0.f ? gear : kBikeFirst) * bikeFinalDrive(spec.model);
    const float slip = controller.GetEngine().GetCurrentRPM() * (glm::two_pi<float>() / 60.f) - speed * ratio / spec.wheelR;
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

constexpr float kSuspensionMin = 0.05f, kSuspensionMax = 0.3f;      
constexpr float kRestLength = 0.23f;                                                          
constexpr float kComHeight = 0.45f;                       
constexpr float kDownforce = 0.2f;
constexpr float kAirGravity = 1.5f;                                   
constexpr float kDamping = 0.8f;
constexpr float kLanded = 0.3f;                                                                   
}              

JPH::RefConst<JPH::Shape> carCollisionShape(const gen::CarSpec& spec, float bottom) {
    static std::mutex mutex;
    static std::map<std::pair<gen::Model, float>, JPH::RefConst<JPH::Shape>> cache;
    const auto key = std::pair(spec.model, bottom);
    const std::lock_guard lock(mutex);
    if (const auto it = cache.find(key); it != cache.end()) return it->second;
    JPH::StaticCompoundShapeSettings parts;
    for (const auto& vertices : gen::carCollisionHull(spec.model, bottom)) {
        if (vertices.empty()) continue;
        JPH::Array<JPH::Vec3> points;
        for (const auto v : vertices) points.push_back(toJolt(v));
        auto hull = JPH::ConvexHullShapeSettings(std::move(points), 0.025f).Create();
        parts.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), hull.Get());
    }
    return cache.emplace(key, parts.Create().Get()).first->second;
}

Vehicle::Vehicle(World& world, const gen::CarSpec& spec, glm::dvec3 pos, float yaw)
    : Vehicle(world,spec,pos,JPH::Quat::sRotation(JPH::Vec3::sAxisY(),yaw)) {}

Vehicle::Vehicle(World& world, const gen::CarSpec& spec, glm::dvec3 pos, JPH::Quat rotation)
    : world_(world), spec_(spec) {
    const bool trailer = spec.model==gen::Model::FreightTrailer;
    const bool bike = gen::isBike(spec.model);
    const auto placed = carCollisionShape(spec, spec.wheelR);
    const auto withCom = [&](float com) {
        return JPH::RefConst<JPH::Shape>(
            JPH::OffsetCenterOfMassShapeSettings(JPH::Vec3(0.0f, com, 0.0f) - placed->GetCenterOfMass(), placed).Create().Get());
    };
    JPH::BodyCreationSettings body(withCom(bike ? .19f : kComHeight), JPH::RVec3(pos.x, pos.y, pos.z),
                                   rotation,
                                   JPH::EMotionType::Dynamic, layers::kMoving);
    const float lower = spec.wheelR, upper = gen::carInertiaHeight(spec.model);
    const JPH::BoxShape inertiaBody(JPH::Vec3(spec.half.x, (upper - lower) * 0.5f, spec.half.z), 0.05f);
    body.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
    body.mMassPropertiesOverride = inertiaBody.GetMassProperties();
    body.mMassPropertiesOverride.ScaleToMass(spec.mass);
    body.mLinearDamping = spec.torqueNm > 900.0f ? .05f : 0.0f;                                                  
    body.mUserData = tag::kCar;
    JPH::BodyInterface& bi = world.bodies();
    body_ = bi.CreateAndAddBody(body, JPH::EActivation::Activate);

    JPH::VehicleConstraintSettings vehicle;
    vehicle.mMaxPitchRollAngle = JPH::JPH_PI;
    const float fz = spec.wheelbase * 0.5f;
    const JPH::Vec3 at[4] = {{spec.track, 0.0f, fz}, {-spec.track, 0.0f, fz},
                             {spec.track, 0.0f, -fz}, {-spec.track, 0.0f, -fz}};
    for (int i = 0; i < 4; ++i) {
        JPH::WheelSettingsWV* w = wheelSettings_[std::size_t(i)] = new JPH::WheelSettingsWV;
        w->mPosition = at[i] + JPH::Vec3(0.0f, spec.wheelR + kRestLength, trailer ? -4.25f : 0.f);
        w->mSuspensionMinLength = kSuspensionMin;
        w->mSuspensionMaxLength = kSuspensionMax;
        w->mSuspensionSpring.mFrequency = 1.6f;
        w->mSuspensionSpring.mDamping = kDamping;
        w->mRadius = spec.wheelR;
        w->mWidth = 2.0f * spec.wheelHalfWidth;
        if (bike) {
            // Two contacts share each wheel. Road resistance is applied at the body.
            w->mInertia = .32f;
            w->mAngularDamping = .01f;
        }
        w->mMaxSteerAngle = i < 2 ? kMaxSteer : 0.0f;
        w->mMaxBrakeTorque = spec.mass * 9.81f * spec.wheelR * 0.55f;
        w->mMaxHandBrakeTorque = i < 2 ? 0.0f : 4000.0f;
        setLongitudinalGrip(i);
        vehicle.mWheels.push_back(w);
        grip_[std::size_t(i)] = 0.0f;
        setGrip(i, 1.0f);
    }
    JPH::WheeledVehicleControllerSettings* controller = new JPH::WheeledVehicleControllerSettings;
    controller->mEngine.mMaxTorque = spec.torqueNm;
    controller->mEngine.mMaxRPM = spec.maxRpm;
    const bool v8 = spec.model==gen::Model::Saetta;
    if (v8) {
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
    if (bike) {
        controller->mEngine.mInertia = .10f;
        controller->mEngine.mAngularDamping = .02f;
        auto& box = controller->mTransmission;
        box.mGearRatios = {kBikeFirst,1.91f,1.57f,1.32f,1.13f,1.f};
        box.mShiftUpRPM = .95f * spec.maxRpm;
        box.mShiftDownRPM = .47f * spec.maxRpm;
        box.mSwitchTime = .08f;
    }
    controller->mTransmission.mClutchStrength = kClutch;
    controller->mDifferentials.resize(2);                                              
    for (int d = 0; d < 2; ++d) {
        if (bike) controller->mDifferentials[d].mDifferentialRatio = bikeFinalDrive(spec.model);
        controller->mDifferentials[std::size_t(d)].mLeftWheel = 2 * d;
        controller->mDifferentials[std::size_t(d)].mRightWheel = 2 * d + 1;
        controller->mDifferentials[std::size_t(d)].mEngineTorqueRatio = bike ? float(d) : v8 ? (d ? .72f : .28f) : .5f;
    }
    vehicle.mController = controller;
    vehicle.mAntiRollBars.resize(2);
    vehicle.mAntiRollBars[0].mLeftWheel = 0, vehicle.mAntiRollBars[0].mRightWheel = 1;
    vehicle.mAntiRollBars[1].mLeftWheel = 2, vehicle.mAntiRollBars[1].mRightWheel = 3;

    JPH::Body* b = world.system().GetBodyLockInterfaceNoLock().TryGetBody(body_);
    constraint_ = new JPH::VehicleConstraint(*b, vehicle);
    configureTireFriction();
    constraint_->SetVehicleCollisionTester(new JPH::VehicleCollisionTesterCastCylinder(layers::kWheel));
    world.system().AddConstraint(constraint_);
    world.system().AddStepListener(constraint_);
    prev_ = cur_ = read();
    if (spec.model==gen::Model::Semi) {
        const auto forward = rotation * JPH::Vec3::sAxisZ();
        hitch(pos,std::atan2(forward.GetX(),forward.GetZ()));
    }
}

Vehicle::~Vehicle() {
    if (hitch_) world_.system().RemoveConstraint(hitch_);
    if (!bikeDown()) {
        world_.system().RemoveStepListener(constraint_);
        world_.system().RemoveConstraint(constraint_);
    }
    world_.bodies().RemoveBody(body_);
    world_.bodies().DestroyBody(body_);
}

Vehicle::Pose Vehicle::read() const {
    const JPH::BodyInterface& bi = world_.bodies();
    const JPH::RVec3 p = bi.GetPosition(body_);
    const JPH::Quat q = bi.GetRotation(body_);
    return {{p.GetX(), p.GetY(), p.GetZ()}, glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ())};
}

glm::vec3 Vehicle::velocity() const { return toGlm(world_.bodies().GetLinearVelocity(body_)); }

float Vehicle::forwardSpeed() const { return glm::dot(velocity(), cur_.rot * glm::vec3(0, 0, 1)); }

float Vehicle::heading() const {
    const glm::vec3 f = cur_.rot * glm::vec3(0, 0, 1);
    return std::atan2(f.x, -f.z);
}

int Vehicle::wheelsOnGround() const {
    if (bikeDown()) return 0;
    int n = 0;
    for (JPH::uint i = 0; i < 4; ++i) n += constraint_->GetWheel(i)->HasContact() ? 1 : 0;
    return n;
}

void Vehicle::drive(const DriveInput& in, float dt) {
    if (bikeDown()) return;
    if (trailer_) trailer_->drive({.handbrake=in.handbrake, .brake=in.brake || in.throttle*forwardSpeed()<-.2f},dt);
    const float speed = forwardSpeed();
    const bool surfaceChanged = std::exchange(paved_, in.asphalt) != in.asphalt;
    float forward = std::clamp(in.throttle, -1.0f, 1.0f), brake = in.brake ? 1.0f : 0.0f;
    if (forward * speed < 0.0f && std::abs(speed) > 1.0f) forward = 0.0f, brake = 1.0f;                           
    if (serviceBrake_ != (brake > 0.0f)) {
        serviceBrake_ = brake > 0.0f;
        for (int i = 0; i < int(wheelSettings_.size()); ++i) setLongitudinalGrip(i);
    }
    auto* c = static_cast<JPH::WheeledVehicleController*>(constraint_->GetController());
    if (gen::isBike(spec_.model)) {
        steerBike(in, speed, dt);
        balanceBike(in, speed, dt);
        forward = bikeGrip(in, speed, dt, forward);
        forward = bikeClutch(*c, spec_, in, speed, forward);
    } else steerCar(in, speed, dt);
    c->SetDriverInput(forward, steer_, brake, in.handbrake ? 1.0f : 0.0f);
    braking_ = brake > 0.0f && std::abs(speed) > 3.0f ? braking_ + dt : 0.0f;
    const auto smooth = [](float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    };
    const float lock = in.asphalt ? 0.0f : smooth((braking_ - kLockAfter) / 1.5f), fast = smooth((std::abs(speed) - 38.0f) / 7.0f);
    const float push = in.asphalt ? 1.0f : 1.0f - 0.35f * smooth((std::abs(speed) - 14.0f) / 32.0f);
    const float power = in.asphalt ? 1.0f : 1.0f - 0.35f * std::max(forward, 0.0f) * std::abs(steer_) * smooth((std::abs(speed) - 4.0f) / 6.0f);
    const float front = (1.0f - 0.55f * lock) * push, rear = (1.0f - lock * (0.2f + 0.6f * fast)) * power;
    if (!gen::isBike(spec_.model))
        for (int i = 0; i < 4; ++i) setGrip(i, i < 2 ? front : in.handbrake ? std::min(rear, 0.15f) : rear, surfaceChanged);
    load_ = std::abs(forward);
    const bool braking = brake != 0.f || in.handbrake;
    if (forward != 0.f || in.steer != 0.f || (braking && std::abs(speed) > .05f))
        world_.bodies().ActivateBody(body_);
}

float Vehicle::rpm() const {
    return static_cast<const JPH::WheeledVehicleController*>(constraint_->GetController())->GetEngine().GetCurrentRPM();
}

void Vehicle::afterStep() {
    firstFrame_ = false;
    if (trailer_) trailer_->afterStep();
    prev_ = cur_;
    cur_ = read();
    if (gen::isBike(spec_.model)) {
        bikeFall();
        if (bikeDown()) return;
    }
    landed_ = wheelsOnGround() == 0 ? kLanded : std::max(landed_ - World::kStep, 0.0f);
    trip();
    const glm::vec3 v = velocity();
    const glm::vec3 horizontal(v.x, 0, v.z);
    const float roadSpeed = glm::length(horizontal);
    if (roadSpeed > .1f) {
        const float resistance = std::min(resistanceForce(spec_, roadSpeed, wheelsOnGround() > 0), spec_.mass * roadSpeed / World::kStep);
        world_.bodies().AddForce(body_, toJolt(-horizontal * (resistance / roadSpeed)));
    }
    const float push = gen::isBike(spec_.model) ? 0.f : spec_.model==gen::Model::Saetta ? wingLoad(forwardSpeed())
        : kDownforce * 9.81f * spec_.mass * glm::dot(v, v) / (30.0f * 30.0f);
    const float fall = wheelsOnGround() == 0 ? kAirGravity * 9.81f * spec_.mass : 0.0f;
    if (fall > 0.0f) world_.bodies().AddForce(body_, JPH::Vec3(0.0f, -fall, 0.0f));
    if (push > 1.0f) world_.bodies().AddForce(body_, toJolt(cur_.rot * glm::vec3(0.0f, -push, 0.0f)));
}

glm::mat4 Vehicle::body(float alpha, glm::dvec3 origin) const {
    const glm::vec3 p(precisePosition(alpha) - origin);
    const glm::quat q = glm::slerp(prev_.rot, cur_.rot, alpha);
    return glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(q);
}

glm::vec2 Vehicle::renderSway() const {
    if (gen::isBike(spec_.model)) return {0.f, rider_.lean};
    const auto& s = suspension_;
    const float pitch = 0.35f * (s[2] + s[3] - s[0] - s[1]) / spec_.wheelbase;
    const float roll = 0.22f * (s[0] + s[2] - s[1] - s[3]) / spec_.track;
    return {std::clamp(pitch, -0.045f, 0.045f), std::clamp(roll, -0.075f, 0.075f)};
}

glm::mat4 Vehicle::visualBody(float alpha, glm::dvec3 origin) const {
    return sprungBody(body(alpha, origin), renderSway());
}

std::array<glm::mat4, 4> Vehicle::wheels() const {
    std::array<glm::mat4, 4> out{};
    for (int i = 0; i < 4; ++i) {
        const JPH::Mat44 m = constraint_->GetWheelLocalTransform(
            JPH::uint(i), i % 2 == 0 ? -JPH::Vec3::sAxisX() : JPH::Vec3::sAxisX(), JPH::Vec3::sAxisY());
        glm::mat4 g;
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) g[c][r] = m(JPH::uint(r), JPH::uint(c));
        // Before the first collision query Jolt reports full droop.
        if (firstFrame_) g[3].y = spec_.wheelR;
        out[std::size_t(i)] = g;
    }
    // Draw and ray-test one centred tyre per axle, averaging the two contact heights.
    if (gen::isBike(spec_.model)) for (auto i : {0, 2}) {
        out[i][3].x = 0;
        out[i][3].y = .5f * (out[i][3].y + out[i+1][3].y);
        out[i+1] = out[i];
    }
    return out;
}

void Vehicle::wheelJoints(const glm::mat4& body, glm::mat4* out) const {
    const auto frame = gen::isBike(spec_.model) ? sprungBody(body, renderSway()) : body;
    const std::array<glm::mat4, 4> w = wheels();
    for (std::size_t i = 0; i < 4; ++i) {
        out[i] = frame * w[i];
        if (flat_[i]) setFlat(out[i], spec_.wheelR * (1.0f - kFlatRadius), spec_.wheelR * kFlatRadius);
    }
}

int Vehicle::wheelOnRay(glm::vec3 from, glm::vec3 dir, float maxDist) const {
    const glm::mat4 b = gen::isBike(spec_.model) ? visualBody(1.f) : body(1.f);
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

void Vehicle::trip() {
    const glm::vec3 right = cur_.rot * glm::vec3(1, 0, 0), up = cur_.rot * glm::vec3(0, 1, 0);
    const float lateral = glm::dot(velocity(), right);
    tripped_ = std::max(tripped_ - World::kStep, 0.0f);
    for (int i = 0; i < 4; ++i) {
        const JPH::Wheel* w = constraint_->GetWheel(JPH::uint(i));
        const float length = w->HasContact() ? w->GetSuspensionLength() : kSuspensionMax;
        const float jolt = suspension_[std::size_t(i)] - length;
        suspension_[std::size_t(i)] = length;
        const float side = i % 2 == 0 ? 1.0f : -1.0f;                                    
        if (jolt < 0.06f || side * lateral < kTripSpeed || tripped_ > 0.0f || landed_ > 0.0f || up.y < 0.7f) continue;
        tripped_ = 1.0f;
        const float speed = std::abs(lateral);
        const float spin = std::clamp((speed - kTripSpeed) * 0.63f - 1.95f + std::max(0.0f, speed - 10.0f) * 0.4f,
                                      0.6f, 6.0f);
        const glm::vec3 axis = glm::normalize(glm::cross(up, right * side));
        world_.bodies().AddLinearAndAngularVelocity(body_, toJolt(up * 1.0f), toJolt(axis * spin));
        ++trips_;
    }
}

void Vehicle::teleport(glm::dvec3 at) {
    if (bikeDown()) {
        world_.bodies().SetShape(body_,rider_.ridingShape,false,JPH::EActivation::Activate);
        world_.system().AddConstraint(constraint_);
        world_.system().AddStepListener(constraint_);
    }
    const auto f = cur_.rot * glm::vec3(0, 0, 1);
    world_.relocate(body_, at, std::atan2(f.x, f.z));
    if (trailer_) alignTrailer(at,std::atan2(f.x,f.z));
    for (JPH::uint i = 0; i < 4; ++i) constraint_->GetWheel(i)->SetAngularVelocity(0.0f);
    steer_ = load_ = braking_ = held_ = tripped_ = 0.0f;
    rider_ = {};
    steeringAuthority_ = {};
    steeringGrip_ = {};
    roadKeys_.reset();
    prev_ = cur_ = read();
}

bool Vehicle::flip() {
    const glm::vec3 up = cur_.rot * glm::vec3(0, 1, 0);
    if (bikeDown() || up.y > kUpset || glm::length(velocity()) > 5.0f) return false;
    glm::vec3 axis = glm::cross(up, glm::vec3(0, 1, 0));
    axis = glm::length(axis) > 1e-3f ? glm::normalize(axis) : cur_.rot * glm::vec3(0, 0, 1);
    const float angle = std::acos(std::clamp(up.y, -1.0f, 1.0f)), hop = 5.0f;
    const float air = 2.0f * hop / ((1.0f + kAirGravity) * 9.81f);
    world_.bodies().AddLinearAndAngularVelocity(body_, JPH::Vec3(0.0f, hop, 0.0f), toJolt(axis * (angle / air)));
    world_.bodies().ActivateBody(body_);
    return true;
}

}                   
