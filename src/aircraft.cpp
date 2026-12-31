#include "aircraft.hpp"
#include "flight_hold.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace phys {

namespace {

constexpr float kG = wing::gravity;
constexpr float kAlpha0 = wing::alpha0, kStall = 0.3f;
constexpr float kLiftAt = wing::liftAt;
constexpr float kRest = 0.35f;                                             
constexpr float kGearDrag = wing::gearDrag;
constexpr float kGearTime = 2.0f;                          
constexpr float kNoseShare = 0.12f;                                    

float maxG(gen::Craft c) {
    if (c==gen::Craft::Bomber) return 3.f;
    return c == gen::Craft::Fighter ? 9.f : c == gen::Craft::Widebody ? 2.5f : c == gen::Craft::Jet ? 3.5f : 4.5f;
}

}              

Aircraft::Aircraft(World& world, gen::Craft craft, const terrain::Island& island, glm::dvec3 pos, float yaw)
    : world_(world), island_(island), craft_(craft), spec_(gen::craftSpec(craft)) {
    JPH::StaticCompoundShapeSettings shape;
    const auto box=[&](glm::vec3 at,glm::vec3 half) {
        shape.AddShape(toJolt(at),JPH::Quat::sIdentity(),new JPH::BoxShape(toJolt(half),.05f));
    };
    box(spec_.hullCentre,spec_.hullHalf);
    box(spec_.wingCentre,spec_.wingHalf);
    if (craft==gen::Craft::Bomber) {
        box({0,2.95f,-6.9f},{4.f,.12f,.85f});
        for (float side:{-1.f,1.f}) {
            box({side*gen::kBomberEngine,2.2f,1.f},{.71f,.72f,2.26f});
            box({side*3.83f,3.8f,-7.f},{.085f,1.34f,.65f});
        }
    }
    if (craft==gen::Craft::Widebody) {
        box({0,11.1f,-26.8f},{.3f,6.8f,3.8f});
        box({0,7.2f,-26.f},{10.4f,.24f,2.4f});
        for (float side : {1.f,-1.f}) {
            box({side*10.5f,2.63f,7.f},{1.45f,1.45f,2.2f});
            box({side*19.5f,3.1f,2.4f},{1.45f,1.45f,2.2f});
        }
    }
    const JPH::RefConst<JPH::Shape> boxes = shape.Create().Get();
    const JPH::RefConst<JPH::Shape> placed =
        JPH::OffsetCenterOfMassShapeSettings(toJolt(rollCentre()) - boxes->GetCenterOfMass(), boxes).Create().Get();
    JPH::BodyCreationSettings body(placed, JPH::RVec3(pos.x, pos.y + 0.02f, pos.z),
                                   JPH::Quat::sRotation(JPH::Vec3::sAxisY(), yaw), JPH::EMotionType::Dynamic, layers::kMoving);
    body.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    body.mMassPropertiesOverride.mMass = spec_.mass;
    body.mLinearDamping = 0.0f;
    body.mAngularDamping = 0.1f;
    body.mMaxLinearVelocity = 1500.0f;
    body.mMotionQuality = JPH::EMotionQuality::LinearCast;
    body.mUserData = tag::kAircraft;
    body_ = world.bodies().CreateAndAddBody(body, JPH::EActivation::Activate);
    prev_ = cur_ = read();
}

Aircraft::~Aircraft() {
    world_.bodies().RemoveBody(body_);
    world_.bodies().DestroyBody(body_);
}

glm::vec3 Aircraft::rollCentre() const {
    const float y = heli() ? spec_.hullCentre.y : spec_.wingCentre.y;
    return {0.0f, y, glm::mix(spec_.mainL.z, spec_.nose.z, kNoseShare)};
}

Aircraft::Pose Aircraft::read() const {
    const JPH::BodyInterface& bi = world_.bodies();
    const JPH::RVec3 p = bi.GetPosition(body_);
    const JPH::Quat q = bi.GetRotation(body_);
    return {{p.GetX(), p.GetY(), p.GetZ()}, glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ())};
}

glm::vec3 Aircraft::velocity() const {
    return toGlm(suspended_ ? suspended_->linear : world_.bodies().GetLinearVelocity(body_));
}

Aircraft::Motion Aircraft::motion() const {
    if (suspended_) return *suspended_;
    const auto& bi=world_.bodies();
    return {bi.GetLinearVelocity(body_),bi.GetAngularVelocity(body_)};
}

// The world keeps stepping for nearby traffic. Retain the same collision
// shape and ID, but suspend motion while gear support is unavailable.
void Aircraft::suspend(bool pause) {
    if (pause==suspended_.has_value()) return;
    auto& bi=world_.bodies();
    if (pause) {
        suspended_=motion();
        bi.SetLinearAndAngularVelocity(body_,JPH::Vec3::sZero(),JPH::Vec3::sZero());
        bi.SetMotionType(body_,JPH::EMotionType::Kinematic,JPH::EActivation::DontActivate);
        prev_=cur_;
    } else {
        bi.SetMotionType(body_,JPH::EMotionType::Dynamic,JPH::EActivation::Activate);
        bi.SetLinearAndAngularVelocity(body_,suspended_->linear,suspended_->angular);
        suspended_.reset();
    }
}

glm::mat4 Aircraft::body(float alpha) const {
    const glm::vec3 p(precisePosition(alpha));
    const glm::quat q = glm::slerp(prev_.rot, cur_.rot, alpha);
    return glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(q);
}

glm::dvec3 Aircraft::door(glm::vec3 local) const {
    glm::dvec3 d = worldPoint(local);
    d.y = groundAt(d + glm::dvec3(0.0, 2.0, 0.0));
    return d;
}

float Aircraft::groundAt(glm::dvec3 p) const {
    const float h = std::max(float(island_.ground({p.x, p.z})), 0.0f);                          
    return std::max(h, world_.groundBelow(p.x, p.z, p.y + 0.5f, h - 1.0f));
}

void Aircraft::resume(const Aircraft& old) {
    auto& dst=world_.bodies();
    const auto& src=old.world_.bodies();
    const auto at=cur_.pos;
    dst.SetPositionAndRotation(body_,JPH::RVec3(at.x,old.cur_.pos.y,at.z),
                               src.GetRotation(old.body_),JPH::EActivation::Activate);
    const auto v=old.motion();
    dst.SetLinearAndAngularVelocity(body_,v.linear,v.angular);
    prev_=cur_=read();
    in_=old.in_; lastVel_=old.lastVel_; throttle_=old.throttle_; prop_=old.prop_;
    gearDown_=old.gearDown_; gear_=old.gear_; hold_=old.hold_; altitude_=old.altitude_;
    collective_=old.collective_; reverse_=old.reverse_; rudder_=old.rudder_;
    impact_=old.impact_; crashed_=old.crashed_; flat_=old.flat_;
}

void Aircraft::teleport(glm::dvec3 at) {
    suspend(false);
    const auto f = forward();
    const float yaw = std::atan2(f.x, f.z);
    const float speed = heli() ? 0.0f : std::max(spec_.vTakeoff * 1.8f, glm::length(velocity()));
    lastVel_ = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * speed;
    world_.relocate(body_, at, yaw, lastVel_);
    prev_ = cur_ = read();
    wheels_ = 0;
    hold_ = {};
    collective_ = 0.5f;
    throttle_ = heli() ? 1.0f : std::max(throttle_, 0.65f);
    reverse_ = rudder_ = 0.0f;
    altitude_ = float(at.y - std::max(0.0, island_.ground({at.x, at.z})));
}

void Aircraft::toggleGear() {
    if (wheels_ == 0 && !crashed_ && (gen::jet(craft_) || craft_ == gen::Craft::Bomber))
        gearDown_ = !gearDown_;
}

bool Aircraft::toggleFlightHold() {
    if (hold_.active || crashed_ || onGround() || body(1.f)[1].y<=.2f) {
        hold_.active=false;
        return false;
    }
    const auto v=velocity(),f=forward();
    if (heli() ? throttle_<.95f : glm::dot(v,f)<spec_.vTakeoff*.93f) return false;
    hold_={true,heli() ? glm::vec3(v.x,0.f,v.z) : v,cur_.pos.y,std::atan2(f.x,f.z)};
    return true;
}

void Aircraft::fly(const FlightInput& in, float dt) {
    if (suspended_) return;
    in_ = crashed_ ? FlightInput{} : in;
    if (heli()) {
        if (!in_.piloted || onGround() || std::abs(in_.throttle) + std::abs(in_.rudder) +
            std::abs(in_.pitch) + std::abs(in_.roll) > .01f) hold_.active = false;
        if (!hold_.active)
            collective_ = glm::mix(collective_, .5f * (1.0f + in_.throttle), std::min(dt * 8.0f, 1.0f));
        throttle_ = std::clamp(throttle_ + (in_.piloted ? 1.0f : -0.25f) * dt / 3.0f, 0.0f, 1.0f);
        prop_ = std::fmod(prop_ + 30.0f * throttle_ * dt, 6.2831853f);
        return;
    }
    if (!in_.piloted || onGround() || in_.brake || std::abs(in_.throttle)+std::abs(in_.rudder)+
        std::abs(in_.pitch)+std::abs(in_.roll)>.01f) hold_.active=false;
    throttle_ = crashed_ ? 0.0f : std::clamp(throttle_ + in.throttle * 0.5f * dt, 0.0f, 1.0f);
    const bool backing = !crashed_ && throttle_ < .005f && wheels_ >= 2 && in_.throttle < -.1f &&
                         glm::dot(velocity(),forward()) < .12f && glm::length(velocity()) < 11.0f && !in_.brake;
    reverse_ = backing ? .10f : 0.0f;
    gear_ = std::clamp(gear_ + (gearDown_ ? dt : -dt) / kGearTime, 0.0f, 1.0f);
    if (spec_.prop.y > 0.0f) prop_ = std::fmod(prop_ + (8.0f + 40.0f * throttle_) * dt * float(!crashed_), 6.2831853f);
}

void Aircraft::afterStep(const fire::Scene* trees) {
    if (suspended_) return;
    prev_ = cur_;
    cur_ = read();
    const glm::vec3 v = velocity();
    if (world_.postStrike(body_) > kCrashStop || glm::length(v - lastVel_ - glm::vec3(0.0f, -kG * World::kStep, 0.0f)) > kCrashStop) crashed_ = true;
    altitude_ = cur_.pos.y - std::max(float(island_.ground({cur_.pos.x, cur_.pos.z})), 0.0f);
    wheels_ = 0;
    if (altitude_ < 40.f || (heli() && cur_.pos.y-groundAt(cur_.pos)<4.0)) {
        if (gear_ > 0.99f && !crashed_) gearForces();
        probes();
    }
    if (trees && heli() && !crashed_ && throttle_>0.f && altitude_<90.f) rotorTrees(*trees);
    if (!crashed_) heli() ? rotor() : aero();
    lastVel_ = velocity();
}

void Aircraft::gearForces() {
    JPH::BodyInterface& bi = world_.bodies();
    const float m = spec_.mass, dt = World::kStep, rest = spec_.strut * kRest;
    struct Leg {
        glm::vec3 at;
        float share;
        bool nose;
    };
    const float main = (1.0f - kNoseShare) * 0.5f;
    const Leg legs[3] = {{spec_.nose, kNoseShare, true}, {spec_.mainL, main, false}, {{-spec_.mainL.x, spec_.mainL.y, spec_.mainL.z}, main, false}};
    glm::vec3 fwd = forward();
    fwd.y = 0.0f;
    if (glm::length(fwd) < 0.1f) return;
    fwd = glm::normalize(fwd);
    const float speed = glm::length(velocity());
    const float steer = heli() ? 0.0f : -in_.rudder * .74f / (1.0f + (speed / 19.0f) * (speed / 19.0f));                     
    const bool braking = in_.throttle < -.1f && throttle_ < .015f && reverse_ == 0.f;
    const float mainRoll = braking ? (gen::propPlane(craft_) ? .46f : .55f) : .023f;
    for (int i = 0; i < gen::kCraftWheels; ++i) {
        const Leg& l = legs[i];
        const float sag = flat(i) ? gen::craftWheel(spec_, i).radius * (1.0f - kFlatRadius) : 0.0f;
        const glm::dvec3 top = cur_.pos + glm::dvec3(cur_.rot * (l.at + glm::vec3(0.0f, spec_.strut - rest + sag, 0.0f)));
        const float h = groundAt(top), d = top.y - h;
        if (d >= spec_.strut) continue;
        ++wheels_;
        const float c = std::min(spec_.strut - d, spec_.strut);
        const glm::vec3 vp = toGlm(bi.GetPointVelocity(body_, JPH::RVec3(top.x, top.y, top.z)));
        if (c > spec_.strut * 0.98f && vp.y < -kCrashSink) crashed_ = true;
        const float k = l.share * m * kG / rest, damp = 1.4f * std::sqrt(k * l.share * m);
        const bool support = l.nose && gen::propPlane(craft_) && c > rest;
        const float spring = k * (c + (support ? 6.f * (c - rest) : 0.f));
        const float n = std::max(0.f, spring - damp * vp.y * (support ? 2.5f : 1.f));
        const glm::vec3 fw = l.nose ? glm::vec3(fwd.x * std::cos(steer) + fwd.z * std::sin(steer), 0.0f, fwd.z * std::cos(steer) - fwd.x * std::sin(steer)) : fwd;
        const glm::vec3 lw(fw.z, 0.0f, -fw.x);
        // The narrow skid stance and high centre of mass amplify a
        // lateral impulse into roll. Bleed off slip over several steps
        // so the two skids don't overcorrect in alternating directions.
        const float grip = l.share * m / dt * (heli() ? .14f : .5f);
        const float sideGrip = n * (flat(i) ? .22f : heli() ? .85f : .63f);
        const float lat = std::clamp(-glm::dot(vp, lw) * grip, -sideGrip, sideGrip);
        const float roll = flat(i) ? .16f : heli() ? .6f : l.nose ? .023f : mainRoll;
        const float lon = std::clamp(-glm::dot(vp, fw) * grip, -roll * n, roll * n);
        const glm::vec3 f = glm::vec3(0.0f, n, 0.0f) + lw * lat + fw * lon;
        bi.AddForce(body_, toJolt(f), JPH::RVec3(top.x, h, top.z));
    }
}

int Aircraft::wheelOnRay(glm::vec3 from, glm::vec3 dir, float& distance) const {
    if (heli() || gear_ < 0.05f) return -1;
    const glm::quat inverse = glm::conjugate(cur_.rot);
    const glm::vec3 pivot = spec_.gearPivot();
    const glm::vec3 local = pivot + (inverse * glm::vec3(glm::dvec3(from) - cur_.pos) - pivot) / gear_;
    const glm::vec3 ray = inverse * dir / gear_;
    const glm::vec2 along(ray.y, ray.z);
    const float a = glm::dot(along, along);
    int hit = -1;
    for (int i = 0; i < gen::kCraftWheels; ++i) {
        const gen::CraftWheel wheel = gen::craftWheel(spec_, i);
        const float compression = flat(i) ? kFlatRadius : 1.f;
        const float radius = wheel.radius * compression;
        for (int tyre=0;tyre<wheel.tyres;++tyre) {
            const glm::vec3 offset = local - wheel.centre(tyre,compression);
            float near = 0.0f, far = distance;
            if (std::abs(ray.x) > 1e-6f) {
                const float p = (-wheel.halfWidth - offset.x) / ray.x, q = (wheel.halfWidth - offset.x) / ray.x;
                near = std::max(near, std::min(p, q));
                far = std::min(far, std::max(p, q));
            } else if (std::abs(offset.x) > wheel.halfWidth) continue;
            const glm::vec2 across(offset.y, offset.z);
            const float c = glm::dot(across, across) - radius * radius;
            if (a > 1e-8f) {
                const float b = glm::dot(across, along), disc = b * b - a * c;
                if (disc < 0.0f) continue;
                const float root = std::sqrt(disc);
                near = std::max(near, (-b - root) / a);
                far = std::min(far, (-b + root) / a);
            } else if (c > 0.0f) continue;
            if (near <= far) hit = i, distance = near;
        }
    }
    return hit;
}

void Aircraft::puncture(int wheel) {
    if (heli() || wheel < 0 || wheel >= gen::kCraftWheels || flat(wheel)) return;
    flat_[std::size_t(wheel)] = true;
    world_.bodies().ActivateBody(body_);
}

void Aircraft::probes() {
    JPH::BodyInterface& bi = world_.bodies();
    for (std::size_t i = 0; i < spec_.probes.size(); ++i) {
        const glm::dvec3 w = cur_.pos + glm::dvec3(cur_.rot * spec_.probes[i]);
        const float pen = groundAt(w) - w.y;
        if (pen <= 0.0f) continue;
        glm::vec3 v = velocity();
        if ((i != 1 && glm::length(v) > kCrashScrape) || v.y < -4.0f) crashed_ = true;
        cur_.pos.y += pen;
        bi.SetPosition(body_, JPH::RVec3(cur_.pos.x, cur_.pos.y, cur_.pos.z), JPH::EActivation::Activate);
        v.y = std::max(v.y, 0.0f);
        v.x *= 0.97f, v.z *= 0.97f;
        bi.SetLinearVelocity(body_, toJolt(v));
        bi.SetAngularVelocity(body_, bi.GetAngularVelocity(body_) * 0.9f);
    }
}

void Aircraft::aero() {
    JPH::BodyInterface& bi = world_.bodies();
    const float m = spec_.mass;
    const glm::quat q = cur_.rot;
    const glm::vec3 fwd = q * glm::vec3(0, 0, 1), up = q * glm::vec3(0, 1, 0), left = q * glm::vec3(1, 0, 0);
    const auto v=velocity();
    const float speed=glm::length(v);
    if (onGround() || speed<spec_.vTakeoff*.78f) hold_.active=false;
    float rollInput=in_.roll,pitchInput=in_.pitch;
    if (hold_.active) {
        const auto controls=wing::trim(craft_,spec_,v,fwd,std::atan2(left.y,up.y),hold_.heading,
            float(hold_.height-cur_.pos.y),std::min(glm::length(hold_.velocity),spec_.vMax),gear_,throttle_,World::kStep);
        rollInput=controls.roll;
        pitchInput=controls.pitch;
        throttle_=controls.throttle;
    }
    const float thrust = throttle_ - (wheels_ >= 2 ? reverse_ : 0.0f);
    // Keep the clean-air drag calibration below. Only forward engine
    // thrust compensates for the light plane's permanently exposed wheels.
    const float power = thrust>0.f ? wing::powerFactor(craft_) : 1.f;
    glm::vec3 f = fwd * (spec_.accel * m * thrust * power);
    if (speed > 1.0f) {
        const glm::vec3 vh = v / speed, vl = glm::conjugate(q) * v;
        const float alpha = std::atan2(-vl.y, vl.z), beta = std::atan2(vl.x, vl.z);
        const float a = std::abs(alpha);
        const float cl = a < kStall ? alpha + kAlpha0
                                    : std::copysign((kStall + kAlpha0) * std::max(0.35f, 1.0f - (a - kStall) * 3.0f), alpha);
        const float kLift = m * kG / (kLiftAt * spec_.vTakeoff * spec_.vTakeoff);
        const float most = maxG(craft_) * m * kG;
        const float lift = std::clamp(kLift * cl * speed * speed, -most, most);
        const glm::vec3 across = up - vh * glm::dot(up, vh);
        if (glm::length(across) > 1e-3f) f += glm::normalize(across) * lift;
        const float cd = spec_.accel * m / (spec_.vMax * spec_.vMax);
        const float extra = 4.0f * std::min(a, 0.6f) * std::min(a, 0.6f) + kGearDrag * gear_ + (in_.brake && wheels_ == 0 ? 1.5f : 0.0f);
        const float idle = (1.0f - throttle_) * (1.0f - throttle_);
        f -= vh * (cd * speed * speed * (1.0f + extra + wing::idleDrag * idle) + wing::idleBrake * idle * m * speed);
        f -= left * std::clamp(kLift * 0.3f * vl.x * speed, -most, most);             

        const float eff = std::min(speed * speed / (spec_.vTakeoff * spec_.vTakeoff), 1.0f);
        const float rate = maxG(craft_) * kG / speed;
        const float onset = spec_.vTakeoff * 1.7f;
        const float fast = glm::smoothstep(onset < spec_.vMax ? onset : spec_.vTakeoff, spec_.vMax, speed);
        rudder_ += (in_.rudder - rudder_) * (1.0f - std::exp(-2.2f * World::kStep));
        const float wantSlip = rudder_ * glm::mix(.34f, .15f, fast) * (1.0f - .28f * std::abs(pitchInput));
        const float yaw = std::clamp(2.3f * (beta - wantSlip), -1.03f * rate, 1.03f * rate);
        glm::vec3 target(std::clamp(-pitchInput * spec_.pitchRate, -1.3f * rate, 1.3f * rate),
                         yaw, rollInput * spec_.rollRate);
        if (alpha > kStall * 0.85f) target.x += (alpha - kStall * 0.85f) * 4.0f;                                  
        if (alpha < -0.2f) target.x -= (-0.2f - alpha) * 4.0f;
        target *= eff;                                  
        if (wheels_ > 0) target.x *= 0.35f;                                
        glm::vec3 w = glm::conjugate(q) * toGlm(bi.GetAngularVelocity(body_));
        const float k = std::min(1.0f, 5.0f * eff * World::kStep);
        if (wheels_ == 0) {
            w.x += (target.x - w.x) * k;
            w.y += (target.y - w.y) * k;
            w.z += (target.z - w.z) * k;
        } else {
            w.x += (target.x - w.x) * k;
            const float bank = std::atan2(left.y, up.y);
            w.z += (-4.2f * bank - w.z) * .26f;
            const float taxiYaw = -in_.rudder * std::min(.55f, .075f * speed) / (1.0f + speed * .036f);
            w.y += (taxiYaw - w.y) * .11f;
        }
        bi.SetAngularVelocity(body_, toJolt(q * w));
    }
    bi.AddForce(body_, toJolt(f));
}

}
