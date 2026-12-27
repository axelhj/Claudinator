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
    : world_(world), spec_(spec) {
                                                                               
    const bool trailer = spec.model==gen::Model::FreightTrailer;
    const bool bike = gen::isBike(spec.model);
    const auto placed = carCollisionShape(spec, spec.wheelR);
    const auto withCom = [&](float com) {
        return JPH::RefConst<JPH::Shape>(
            JPH::OffsetCenterOfMassShapeSettings(JPH::Vec3(0.0f, com, 0.0f) - placed->GetCenterOfMass(), placed).Create().Get());
    };
    JPH::BodyCreationSettings body(withCom(bike ? .19f : kComHeight), JPH::RVec3(pos.x, pos.y, pos.z),
                                   JPH::Quat::sRotation(JPH::Vec3::sAxisY(), yaw),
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
    vehicle.mMaxPitchRollAngle = bike ? .54f : JPH::JPH_PI;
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
    controller->mTransmission.mClutchStrength = 40.0f;
    controller->mDifferentials.resize(2);                                              
    for (int d = 0; d < 2; ++d) {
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
    if (spec.model==gen::Model::Semi) hitch(pos,yaw);
}

Vehicle::~Vehicle() {
    if (hitch_) world_.system().RemoveConstraint(hitch_);
    world_.system().RemoveStepListener(constraint_);
    world_.system().RemoveConstraint(constraint_);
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
    int n = 0;
    for (JPH::uint i = 0; i < 4; ++i) n += constraint_->GetWheel(i)->HasContact() ? 1 : 0;
    return n;
}

void Vehicle::drive(const DriveInput& in, float dt) {
    if (trailer_) trailer_->drive({.handbrake=in.handbrake, .brake=in.brake || in.throttle*forwardSpeed()<-.2f},dt);
    const float speed = forwardSpeed();
    const bool surfaceChanged = std::exchange(paved_, in.asphalt) != in.asphalt;
    float forward = std::clamp(in.throttle, -1.0f, 1.0f), brake = in.brake ? 1.0f : 0.0f;
    if (forward * speed < 0.0f && std::abs(speed) > 1.0f) forward = 0.0f, brake = 1.0f;                           
    if (serviceBrake_ != (brake > 0.0f)) {
        serviceBrake_ = brake > 0.0f;
        for (int i = 0; i < int(wheelSettings_.size()); ++i) setLongitudinalGrip(i);
    }
                                                                             
                                           
    float limit = 1.0f / (1.0f + std::abs(speed) * 0.025f);
    float want = std::clamp(in.steer, -1.0f, 1.0f);
    float response = std::min(dt * 9.2f, 1.0f);
    if (in.keys) {
        const float side = want > 0.0f ? 1.0f : want < 0.0f ? -1.0f : 0.0f;
        const bool sameSide = side == heldSide_;
        const float previousHold = sameSide ? held_ : 0.0f;
        const bool countersteering = !sameSide && side * steer_ < -0.10f;
        held_ = side == 0.0f ? 0.0f : countersteering ? kLightHold : previousHold + dt;
        heldSide_ = side;
        const bool held = held_ >= kLightHold;
        if (!in.asphalt && held && previousHold < kLightHold && !countersteering)
            response = glm::mix(response, 1.0f, keyPrecision(speed));
        want *= keyGain(speed, held);
    } else {
        held_ = heldSide_ = 0.0f;
    }
    if (!in.keys && in.asphalt) {
        limit = roadSteeringLimit(speed, spec_.wheelbase);
        want = std::clamp(in.steer, -1.0f, 1.0f);
        response = 1 - std::exp(-(want == 0 ? 10.5f : 8.0f) * dt);
    }
    if (in.keys) {
        constexpr float slowUnpaved = 10.0f / 3.6f;
        const bool belowGripSpeed = std::abs(speed) < (in.asphalt ? 1.0f : slowUnpaved);
        const auto rollingAngle = !belowGripSpeed && !steeringAuthority_.unlocked
            ? frontRollingAngle(speed) : std::nullopt;
        if (belowGripSpeed && wheelsOnGround() > 0) steeringGrip_ = {};
        steeringGrip_ = estimateSteeringGrip(steeringGrip_, rollingAngle, dt);
        const float precision = tapSteering(speed, spec_.wheelbase, kMaxSteer);
        const float ordinaryLimit = belowGripSpeed ? 1.0f : steeringGripLimit(steeringGrip_, in.steer, kMaxSteer, precision);
        steeringAuthority_ = steeringAuthority(steeringAuthority_, in.steer, ordinaryLimit, dt);
        const float keyLock = steeringAuthority_.limit;
        const float roadSteer = roadKeys_.update(in.steer, speed, spec_.wheelbase, kMaxSteer, dt, steer_, keyLock);
        if (in.asphalt || steeringAuthority_.unlocked) steer_ = roadSteer;
        else {
            const float change = (in.steer == 0.0f ? 20.0f : 10.0f) * dt;
            steer_ += std::clamp((std::clamp(want, -keyLock, keyLock) - steer_) * response, -change, change);
        }
    } else {
        steeringAuthority_ = {};
        steeringGrip_ = {};
        roadKeys_.reset();
        steer_ += (want * limit - steer_) * response;
    }
    auto* c = static_cast<JPH::WheeledVehicleController*>(constraint_->GetController());
                                                                                              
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
    if (trailer_) trailer_->afterStep();
    prev_ = cur_;
    cur_ = read();
    landed_ = wheelsOnGround() == 0 ? kLanded : std::max(landed_ - World::kStep, 0.0f);
    trip();
                                                                                         
    const glm::vec3 v = velocity();
    const glm::vec3 horizontal(v.x, 0, v.z);
    const float roadSpeed = glm::length(horizontal);
    if (roadSpeed > .1f) {
        const float resistance = std::min(resistanceForce(spec_, roadSpeed, wheelsOnGround() > 0), spec_.mass * roadSpeed / World::kStep);
        world_.bodies().AddForce(body_, toJolt(-horizontal * (resistance / roadSpeed)));
    }
    const float push = spec_.model==gen::Model::Saetta ? wingLoad(forwardSpeed())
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
    if (gen::isBike(spec_.model)) {
        const float v = forwardSpeed();
        return {0.f, std::clamp(steer_ * v * v * .022f, -.42f, .42f)};
    }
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
    const auto f = cur_.rot * glm::vec3(0, 0, 1);
    world_.relocate(body_, at, std::atan2(f.x, f.z));
    if (trailer_) alignTrailer(at,std::atan2(f.x,f.z));
    for (JPH::uint i = 0; i < 4; ++i) constraint_->GetWheel(i)->SetAngularVelocity(0.0f);
    steer_ = load_ = braking_ = held_ = tripped_ = 0.0f;
    prev_ = cur_ = read();
}

bool Vehicle::flip() {
    const glm::vec3 up = cur_.rot * glm::vec3(0, 1, 0);
    if (up.y > kUpset || glm::length(velocity()) > 5.0f) return false;
                                                                               
    glm::vec3 axis = glm::cross(up, glm::vec3(0, 1, 0));
    axis = glm::length(axis) > 1e-3f ? glm::normalize(axis) : cur_.rot * glm::vec3(0, 0, 1);
    const float angle = std::acos(std::clamp(up.y, -1.0f, 1.0f)), hop = 5.0f;
    const float air = 2.0f * hop / ((1.0f + kAirGravity) * 9.81f);
    world_.bodies().AddLinearAndAngularVelocity(body_, JPH::Vec3(0.0f, hop, 0.0f), toJolt(axis * (angle / air)));
    world_.bodies().ActivateBody(body_);
    return true;
}

}                   
