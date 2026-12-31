#include "boat_physics.hpp"

#include "sea.hpp"
#include "terrain.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace phys {
namespace {

float mass(gen::BoatKind kind) {
    if (kind == gen::BoatKind::Rowboat) return 210.f;
    if (kind == gen::BoatKind::Transport) return 6200.f;
    if (kind == gen::BoatKind::Fishing) return 1920.f;
    return kind == gen::BoatKind::Sail ? 2200.0f : 1250.0f;
}

}              

Boat::Boat(World& world, gen::BoatKind kind, glm::dvec3 at, float yaw, glm::vec3 velocity)
    : world_(world), kind_(kind) {
    const auto size = gen::boatSize(kind_);
    const glm::vec3 half(size.beam * 0.43f, size.draft * 0.79f, size.length * 0.40f);
    const auto shape = new JPH::BoxShape(toJolt(half), 0.08f);
    const JPH::RefConst<JPH::Shape> placed =
        JPH::OffsetCenterOfMassShapeSettings(JPH::Vec3(0.0f, -0.22f, 0.0f), shape).Create().Get();
    JPH::BodyCreationSettings body(placed, JPH::RVec3(at.x, at.y, at.z),
                                   JPH::Quat::sRotation(JPH::Vec3::sAxisY(), yaw), JPH::EMotionType::Dynamic, layers::kMoving);
    body.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    body.mMassPropertiesOverride.mMass = mass(kind_);
    body.mFriction = 0.42f;
    body.mRestitution = 0.06f;
    body.mLinearDamping = 0.0f;
    body.mAngularDamping = 0.48f;
    body.mAllowSleeping = false;
    body.mMotionQuality = JPH::EMotionQuality::LinearCast;
    body_ = world_.bodies().CreateAndAddBody(body, JPH::EActivation::Activate);
    world_.bodies().SetLinearVelocity(body_, toJolt(velocity));
    previous_ = current_ = read();
}

Boat::~Boat() {
    world_.bodies().RemoveBody(body_);
    world_.bodies().DestroyBody(body_);
}

Boat::Pose Boat::read() const {
    const auto p = world_.bodies().GetPosition(body_);
    const auto q = world_.bodies().GetRotation(body_);
    return {{p.GetX(), p.GetY(), p.GetZ()}, {q.GetW(), q.GetX(), q.GetY(), q.GetZ()}};
}

glm::vec3 Boat::velocity() const { return toGlm(world_.bodies().GetLinearVelocity(body_)); }

void Boat::resume(const Boat& old) {
    auto& dst=world_.bodies();
    const auto& src=old.world_.bodies();
    dst.SetRotation(body_,src.GetRotation(old.body_),JPH::EActivation::Activate);
    dst.SetLinearAndAngularVelocity(body_,src.GetLinearVelocity(old.body_),src.GetAngularVelocity(old.body_));
    previous_=current_=read();
    sailAngle_=old.sailAngle_;
    motorThrottle_=old.motorThrottle_;
}

void Boat::teleport(glm::dvec3 at) {
    const auto f = forward();
    world_.relocate(body_, at, std::atan2(f.x, f.z));
    previous_ = current_ = read();
}

float Boat::heading() const {
    const auto f = forward();
    return std::atan2(f.x, -f.z);
}

glm::mat4 Boat::body(float alpha) const {
    const glm::vec3 pos(precisePosition(alpha));
    return glm::translate(glm::mat4(1.0f), pos) * glm::mat4_cast(glm::slerp(previous_.rot, current_.rot, alpha));
}

void Boat::moor(glm::dvec2 at, glm::dvec2 heading) {
    auto& bodies = world_.bodies();
    const auto p = current_.pos;
    const auto v = velocity();
    const glm::vec2 offset(at - glm::dvec2(p.x, p.z));
    const auto f = forward();
    const float turn = std::atan2(f.z * float(heading.x) - f.x * float(heading.y),
                                 f.x * float(heading.x) + f.z * float(heading.y));
    const glm::vec2 force = 1.6f * offset - 1.8f * glm::vec2(v.x, v.z);
    bodies.AddForce(body_, JPH::Vec3(force.x, 0.0f, force.y) * mass(kind_));
    const float yawRate = bodies.GetAngularVelocity(body_).GetY();
    bodies.AddTorque(body_, JPH::Vec3(0.0f, (2.1f * turn - 2.4f * yawRate) * mass(kind_), 0.0f));
}

void Boat::afterStep() {
    previous_ = current_;
    current_ = read();
}

void Boat::step(const DriveInput& input, float seconds, const terrain::Island* land) {
    auto& bi = world_.bodies();
    const float weight = mass(kind_) * 9.81f;
    const auto size = gen::boatSize(kind_);
    const glm::vec3 v = velocity(), w = toGlm(bi.GetAngularVelocity(body_));
    const glm::vec3 f = forward();
    const float rest = std::min(size.draft * 0.65f, 0.48f);
    const float spring = weight / (4.0f * rest);
    const float damper = mass(kind_) * 1.65f;
    const float brake = input.brake || input.handbrake ? 1.4f : 0.0f;
    motorThrottle_ = gen::powered(kind_) && brake == 0.0f ? std::clamp(input.throttle, -0.32f, 1.0f) : 0.0f;

                                                                                   
                                                                                                 
    float wet = 0.0f;
    for (const float x : {-0.33f, 0.33f})
        for (const float z : {-0.35f, 0.35f}) {
            const glm::vec3 arm = current_.rot * glm::vec3(x * size.beam, -rest, z * size.length);
            const glm::dvec3 p = current_.pos + glm::dvec3(arm);
            const glm::dvec2 at(p.x, p.z);
            float surface = sea::height(at, seconds);
            if (land)
                if (const auto inland = land->inlandWaterLevel(at))
                    surface = glm::mix(surface, float(*inland), glm::smoothstep(0.0f, 1.5f, float(*inland)));
            const float depth = surface - float(p.y);
            if (depth <= 0.0f) continue;
            const float dy = (v + glm::cross(w, arm)).y;
            const float lift = std::clamp(spring * depth - damper * dy, 0.0f, weight * 0.8f);
            bi.AddForce(body_, JPH::Vec3(0.0f, lift, 0.0f), JPH::RVec3(p.x, p.y, p.z));
            wet += std::min(depth / rest, 1.0f) * 0.25f;
        }
    if (wet <= 0.0f) return;
    const glm::vec3 flat(f.x, 0, f.z);
    if (glm::dot(flat, flat) < 1e-6f) return;
    const glm::vec3 along = glm::normalize(flat);
    const glm::vec3 across = glm::vec3(along.z, 0.0f, -along.x);
    const float speed = glm::dot(v, along), sideslip = glm::dot(v, across);

    float thrust = motorThrottle_ * 4.2f;
    const bool runabout=kind_==gen::BoatKind::Motor;
    const float upright=runabout ? glm::smoothstep(.42f,.90f,(current_.rot*glm::vec3(0,1,0)).y) : 1.f;
    thrust*=upright;
    if (kind_ == gen::BoatKind::Fishing) thrust *= .52f;
    if (kind_ == gen::BoatKind::Transport) thrust *= .34f;
    if (kind_ == gen::BoatKind::Rowboat)
        thrust = 1.75f * std::clamp(input.throttle, -.6f, 1.f) * std::max(0.f, std::sin(seconds * 3.8f));
    if (kind_ == gen::BoatKind::Sail) {
        constexpr glm::vec3 wind(5.5f, 0.0f, 3.2f);
        const glm::vec3 windDir = glm::normalize(wind), apparent = wind - glm::vec3(v.x, 0.0f, v.z);
        const float reach = glm::smoothstep(-0.74f, -0.27f, glm::dot(windDir, along));
        thrust = (input.throttle < -0.15f ? 0.0f : 1.25f) * reach;
        sailAngle_ = std::clamp(std::atan2(-glm::dot(apparent, across), std::abs(glm::dot(apparent, along)) + 0.8f),
                                -1.08f, 1.08f);
    }
    if (brake > 0.0f) thrust = 0.0f;
    const float drag = (0.20f + 0.013f * std::abs(speed) + brake) * speed;
    bi.AddForce(body_, toJolt((along * (thrust - drag) - across * (2.1f * sideslip)) * (wet * mass(kind_))));
    const float steer = std::clamp(input.steer, -1.0f, 1.0f);
    const float flow = speed + thrust * 0.35f;
    const float turn = -steer * std::clamp(flow * 0.11f, -0.65f, 0.65f);
    const float rudderWet = runabout ? 1.0f - std::exp(-4.0f * wet) : wet;
    bi.AddTorque(body_, JPH::Vec3(0.0f, (turn - w.y) * rudderWet * mass(kind_) * (kind_ == gen::BoatKind::Transport ? 8.f : 3.f), 0.0f));
    if (runabout && speed > 0.0f) {
        const glm::dvec2 centre(current_.pos.x, current_.pos.z), heading(along.x, along.z);
        const auto liftAt = [&](float force, float at) {
            const auto point = centre + heading * double(size.length * at);
            bi.AddForce(body_, JPH::Vec3(0.0f, force, 0.0f), JPH::RVec3(point.x, current_.pos.y, point.y));
        };
                                                                               
                                                                            
        // The wetted patch retreats towards the transom as the bow lifts
        // clear. Include pitch rate so successive crests cannot keep adding
        // a nose-up impulse to a hull already leaving the water.
        const float trim=glm::smoothstep(.055f,.235f,f.y+.10f*glm::cross(w,f).y);
        const float planing=glm::smoothstep(4.f,11.f,speed)*(1.f-std::exp(-10.f*wet))*upright;
        liftAt(weight*1.35f*planing,glm::mix(.035f,-.085f,trim));
        liftAt(weight*wet*.22f*std::max(thrust,0.f)/4.2f*(1.f-trim),.35f);
    }
}

}                   
