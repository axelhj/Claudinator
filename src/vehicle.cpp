#include "vehicle.hpp"
#include "bike_clutch.hpp"
#include "bike_corner.hpp"
#include "bike_suspension.hpp"
#include "road_drivetrain.hpp"
#include "vehicle_draw.hpp"
#include "vehicle_shape.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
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
    return collision::chassis(spec,bottom);
}

void Vehicle::positionBucket(float angle) {
    const auto step=[](float a){return int(std::round(200.f*a));};
    const int prior=step(liftAngle_);
    liftAngle_=std::clamp(angle,gen::loader::lowStop,gen::loader::highStop);
    if (step(liftAngle_)==prior) return;
    auto shape=collision::chassis(spec_,spec_.wheelR,step(liftAngle_));
    world_.bodies().SetShape(body_,collision::centred(shape,collision::loaderCom),false,JPH::EActivation::Activate);
}

Vehicle::Vehicle(World& world, const gen::CarSpec& spec, glm::dvec3 pos, float yaw)
    : Vehicle(world,spec,pos,JPH::Quat::sRotation(JPH::Vec3::sAxisY(),yaw)) {}

Vehicle::Vehicle(World& world, const gen::CarSpec& spec, glm::dvec3 pos, JPH::Quat rotation)
    : world_(world), spec_(spec) {
    const bool trailer = spec.model==gen::Model::FreightTrailer;
    const bool bike = gen::isBike(spec.model), formula=gen::isFormula(spec.model);
    const bool cart=gen::isCart(spec.model), kart=spec.model==gen::Model::GoKart;
    const bool loader=spec.model==gen::Model::WheelLoader;
    const auto placed = carCollisionShape(spec, spec.wheelR);
    const float comZ=formula ? -.26f : 0.f;
    const float com=formula ? .255f : bike ? .19f : kart ? .21f : cart ? .36f : loader ? collision::loaderCom : kComHeight;
    JPH::BodyCreationSettings body(collision::centred(placed,com,comZ), JPH::RVec3(pos.x, pos.y, pos.z),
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
            w->mInertia = .32f;
            w->mAngularDamping = .01f;
        }
        if (loader) w->mInertia=75.f;
        if (cart) cartWheel(*w,kart);
        if (formula) formulaWheel(*w);
        w->mMaxSteerAngle = i < 2 ? kMaxSteer : 0.0f;
        const float braking = formula ? (i<2 ? 1.37f : 1.03f) : bike ? (i<2 ? kBikeFrontBrake : kBikeRearBrake) : .55f;
        w->mMaxBrakeTorque = spec.mass * 9.81f * spec.wheelR * braking;
        w->mMaxHandBrakeTorque = i < 2 ? 0.0f : loader ? 28000.f : 4000.0f;
        setLongitudinalGrip(i);
        vehicle.mWheels.push_back(w);
        grip_[std::size_t(i)] = 0.0f;
        setGrip(i, 1.0f);
    }
    JPH::WheeledVehicleControllerSettings* controller = new JPH::WheeledVehicleControllerSettings;
    controller->mEngine.mMaxTorque = spec.torqueNm;
    controller->mEngine.mMaxRPM = spec.maxRpm;
    roadTransmission(controller,spec);
    if (bike) bikeGearbox(*controller,spec);
    if (cart) cartDrive(*controller,kart);
    controller->mTransmission.mClutchStrength = kClutch;
    driveAxles(controller->mDifferentials,spec,false);
    vehicle.mController = controller;
    vehicle.mAntiRollBars.resize(2);
    vehicle.mAntiRollBars[0].mLeftWheel = 0, vehicle.mAntiRollBars[0].mRightWheel = 1;
    vehicle.mAntiRollBars[1].mLeftWheel = 2, vehicle.mAntiRollBars[1].mRightWheel = 3;

    JPH::Body* b = world.system().GetBodyLockInterfaceNoLock().TryGetBody(body_);
    constraint_ = new JPH::VehicleConstraint(*b, vehicle);
    configureTireFriction();
    if (formula) constraint_->SetVehicleCollisionTester(new JPH::VehicleCollisionTesterCastSphere(layers::kWheel,.12f));
    else if (bike || roadCar(spec.model)) constraint_->SetVehicleCollisionTester(new WheelContact(*b,bike));
    else constraint_->SetVehicleCollisionTester(new JPH::VehicleCollisionTesterCastCylinder(layers::kWheel));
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

float Vehicle::heading() const {
    const glm::vec3 f = cur_.rot * glm::vec3(0, 0, 1);
    return std::atan2(f.x, -f.z);
}

void Vehicle::drive(const DriveInput& in, float dt) {
    if (spec_.model==gen::Model::WheelLoader && in.bucketLift!=0.f)
        positionBucket(liftAngle_+std::clamp(in.bucketLift,-1.f,1.f)*.36f*dt);
    rider_.pushing=false;
    if (bikeDown()) return;
    const float speed = forwardSpeed();
    const bool surfaceChanged = std::exchange(paved_, in.asphalt) != in.asphalt;
    const bool spinning=(in.burnout || burnout_ || launchLeft_>0.f) && driveBurnout(in,dt,surfaceChanged);
    if (trailer_) trailer_->drive({.handbrake=in.handbrake,.brake=in.brake || (!spinning && in.throttle*speed<-.2f),
                                   .asphalt=in.asphalt,.brakePressure=in.brakePressure},dt);
    if (spinning) return;
    float forward = std::clamp(in.throttle, -1.0f, 1.0f), brake = in.brake ? 1.f : std::clamp(in.brakePressure,0.f,1.f);
    const bool roadStop=in.asphalt && !in.handbrake && (brake>=.99f || std::abs(forward)>=.99f) && roadCar(spec_.model);
    const bool bike=gen::isBike(spec_.model);
    const bool stopping=bike && in.throttle<0 && (speed>.1f || serviceBrake_);
    if (stopping || (forward*speed<0.f && std::abs(speed)>(roadStop ? .1f : 1.f))) forward=0.f, brake=1.f;
    // Finish slow stops on both wheels. Keep the rear lock available at
    // speed and throughout an existing slide.
    if (bike && in.handbrake && std::abs(speed)<6.f && rider_.slide==0.f) brake=1.f;
    // Up transfers braking to the front. Hold the brake through the stop
    // even when S would ordinarily shift into reverse, or Space lock the rear.
    const bool frontBrake=bike && in.pitch==BikePitch::Lower && (in.brake || in.handbrake || in.throttle<0.f);
    if (frontBrake) forward = 0.f, brake = 1.f;
    if (serviceBrake_ != (brake > 0.0f) || (bike && surfaceChanged)) {
        serviceBrake_ = brake > 0.0f;
        for (int i = 0; i < int(wheelSettings_.size()); ++i) setLongitudinalGrip(i);
    }
    auto* c = static_cast<JPH::WheeledVehicleController*>(constraint_->GetController());
    if (bike) {
        if (in.asphalt && speed>3.f) brake *= bikeBrakePressure(speed,rider_.lean,braking_);
        steerBike(in, speed, dt);
        // Both axles may still touch a crest while one entire side
        // unloads. Keep damping roll relative to the road while braking.
        const float fast=glm::smoothstep(13.f,21.f,speed);
        balanceBike(in, speed, dt, forward);
        if ((rider_.bumpTime>0.f || fast>0.f) && !rider_.liftTime && speed>9.f &&
            !in.handbrake && in.asphalt && !flat_[0] && !flat_[2] && !rider_.slide && wheelsOnGround())
            settleBike(world_,*this,speed,rider_.bumpTime,*constraint_,fast);
        if (rider_.kerbTime>0.f && !in.handbrake && !rider_.liftTime && !flat_[0] && !flat_[2] &&
            !in.bareGround && speed>4.f && wheelsOnGround())
            settleKerb(world_,*this,speed,rider_.kerbTime);
        moveRider(in,dt);
        auto drive=in;
        if (rider_.lifted && rider_.liftTime && !rider_.stoppie) drive.throttle=forward;
        forward = bikeGrip(drive, speed, dt, forward);
        if (serviceBrake_ && in.keys && !in.handbrake && !frontBrake && !rider_.liftTime && speed>4.f)
            rider_.driveLimit=bikeCornerBrake(in,spec_,speed,steer_);
        forward = bikeClutch(*c, spec_, drive, speed, forward, steer_, serviceBrake_);
        if (forward<0.f) {
            if (!in.handbrake && wheelsOnGround()) backBike(*c,speed,-forward);
            forward=0.f;
        }
    } else {
        steerCar(in,speed,dt);
        c->GetTransmission().mClutchStrength = roadStop && serviceBrake_ ? .01f : kClutch;
        if (gen::isFormula(spec_.model) && in.asphalt && !serviceBrake_ && !in.handbrake)
            forward=formulaThrottle(*c,spec_,speed,forward);
    }
    // The open clutch leaves no road load to return to idle after both pedals are released.
    if (forward==0.f && c->GetTransmission().GetCurrentGear()==0 && std::abs(speed)<3.5f) {
        auto& engine=c->GetEngine();
        engine.SetCurrentRPM(std::max(engine.mMinRPM,engine.GetCurrentRPM()-1.6f*spec_.maxRpm*dt));
    }
    c->SetDriverInput(forward, steer_, brake, in.handbrake && !frontBrake ? 1.0f : 0.0f);
    braking_ = brake > 0.0f && std::abs(speed) > 3.0f ? braking_ + dt : 0.0f;
    if (!bike) {
        const auto smooth = [](float x) { return glm::smoothstep(0.f,1.f,x); };
        const float lock = in.asphalt ? 0.0f : smooth((braking_ - kLockAfter) / 1.5f), fast = smooth((std::abs(speed) - 38.0f) / 7.0f);
        const float push = in.asphalt ? 1.0f : 1.0f - 0.35f * smooth((std::abs(speed) - 14.0f) / 32.0f);
        const float power = in.asphalt ? 1.0f : 1.0f - 0.35f * std::max(forward, 0.0f) * std::abs(steer_) * smooth((std::abs(speed) - 4.0f) / 6.0f);
        const auto grip=gen::isFormula(spec_.model) && in.asphalt ? RoadGrip{1.28f,1.41f,1.15f}
            : gen::isSaetta(spec_.model) && in.asphalt && !in.handbrake
            ? saettaRoadGrip(speed,in.brake ? 0.f : forward,steer_,glm::dot(velocity(),cur_.rot*glm::vec3(1,0,0)))
            : RoadGrip{(1.f-.55f*lock)*push,(1.f-lock*(.2f+.6f*fast))*power};
        if (roadStop && serviceBrake_) roadCarOverrun(*c,spec_,speed);
        driveGrip_=roadStop && serviceBrake_ && gen::isSaetta(spec_.model) ? saettaBrakeGrip(speed,steer_) : grip.drive;
        for (int i=0;i<4;++i) setGrip(i,i<2 ? grip.front : in.handbrake ? std::min(grip.rear,.15f) : grip.rear,surfaceChanged);
    }
    load_ = std::abs(forward);
    const bool braking = brake != 0.f || in.handbrake;
    if (forward!=0.f || in.steer!=0.f || (braking && std::abs(speed)>.05f)) world_.bodies().ActivateBody(body_);
}

int Vehicle::gear() const {
    return static_cast<const JPH::WheeledVehicleController*>(constraint_->GetController())->GetTransmission().GetCurrentGear();
}

float Vehicle::rpm() const {
    return static_cast<const JPH::WheeledVehicleController*>(constraint_->GetController())->GetEngine().GetCurrentRPM();
}

void Vehicle::afterStep(fx::Particles* effects) {
    firstFrame_ = false;
    if (trailer_) trailer_->afterStep(effects);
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
    tyreEffects(effects,v);
    if (const float roadSpeed=glm::length(horizontal); roadSpeed>.1f) {
        const float resistance = std::min(resistanceForce(spec_, roadSpeed, wheelsOnGround() > 0), spec_.mass * roadSpeed / World::kStep);
        world_.bodies().AddForce(body_, toJolt(-horizontal * (resistance / roadSpeed)));
    }
    const float push = gen::isBike(spec_.model) ? 0.f : fastCar(spec_)
        ? roadDownforce(spec_,forwardSpeed())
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
        if (firstFrame_) g[3].y = spec_.wheelR;
        out[std::size_t(i)] = g;
    }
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

int Vehicle::wheelOnRay(glm::vec3 from, glm::vec3 dir, float maxDist, float* distance) const {
    const glm::mat4 b = gen::isBike(spec_.model) ? visualBody(1.f) : body(1.f);
    const std::array<glm::mat4, 4> w = wheels();
    int best = -1;
    float bestT = maxDist;
    for (int i = 0; i < 4; ++i) {
        const glm::vec3 c(b * w[std::size_t(i)][3]);
        const float t = glm::dot(c - from, dir);
        const auto perpendicular=(c-from)-dir*t;
        const float chord2=spec_.wheelR*spec_.wheelR-glm::dot(perpendicular,perpendicular);
        if (chord2<0.f) continue;
        const float half=std::sqrt(chord2), entry=std::max(0.f,t-half);
        if (t+half<0.f || entry>bestT || (entry==bestT && best>=0)) continue;
        best=i;
        bestT=entry;
    }
    if (distance && best>=0) *distance=bestT;
    return best;
}

void Vehicle::trip() {
    const glm::vec3 right = cur_.rot * glm::vec3(1, 0, 0), up = cur_.rot * glm::vec3(0, 1, 0);
    const float lateral = glm::dot(velocity(), right);
    tripped_ = std::max(tripped_ - World::kStep, 0.0f);
    const bool bike=gen::isBike(spec_.model);
    if (bike) rider_.bumpTime=std::max(0.f,rider_.bumpTime-World::kStep);
    if (spec_.model==gen::Model::SuperBike) {
        rider_.kerbTime=std::max(0.f,rider_.kerbTime-World::kStep);
        if (!rider_.slide && !rider_.liftTime && !landed_ && !bareGround_ && std::abs(steer_)>.003f &&
            forwardSpeed()>4.f && descendingKerb(world_,*this,*constraint_,suspension_,kSuspensionMax))
            rider_.kerbTime=.72f;
    }
    for (int i = 0; i < 4; ++i) {
        const JPH::Wheel* w = constraint_->GetWheel(JPH::uint(i));
        const float length = w->HasContact() ? w->GetSuspensionLength() : kSuspensionMax;
        const float jolt = suspension_[std::size_t(i)] - length;
        suspension_[std::size_t(i)] = length;
        if (bike && std::abs(jolt)>.03f && w->HasContact() && !rider_.liftTime && !rider_.slide &&
            !landed_ && forwardSpeed()>9.f) rider_.bumpTime=.55f;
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

void Vehicle::teleport(glm::dvec3 at, std::optional<glm::vec3> forward) {
    if (bikeDown()) {
        world_.bodies().SetShape(body_,rider_.ridingShape,false,JPH::EActivation::Activate);
        world_.system().AddConstraint(constraint_);
        world_.system().AddStepListener(constraint_);
    }
    const auto f=forward.value_or(cur_.rot*glm::vec3(0,0,1));
    const float yaw=std::atan2(f.x,f.z), pitch=forward ? -std::asin(f.y) : 0.f;
    world_.relocate(body_,at,yaw,{},pitch);
    if (trailer_) alignTrailer(at,yaw,pitch);
    for (JPH::uint i = 0; i < 4; ++i) constraint_->GetWheel(i)->SetAngularVelocity(0.0f);
    steer_ = load_ = braking_ = held_ = tripped_ = launchLeft_ = 0.0f;
    rider_ = {};
    steeringAuthority_ = {};
    steeringGrip_ = {};
    roadKeys_.reset();
    skidKeys_={};
    traces_={}; tyreHeat_={};
    setBurnout(false);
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
