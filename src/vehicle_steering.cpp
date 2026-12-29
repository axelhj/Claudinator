#include "vehicle.hpp"

namespace phys {

std::optional<float> Vehicle::rollingAngle(float speed,int axle) const {
    const auto& bodies = world_.bodies();
    const auto center = bodies.GetCenterOfMassPosition(body_);
    const glm::vec3 linear = velocity();
    const glm::vec3 angular = toGlm(bodies.GetAngularVelocity(body_));
    const glm::vec3 forward = cur_.rot * glm::vec3(0, 0, 1);
    const glm::vec3 up = cur_.rot * glm::vec3(0, 1, 0);
    float angle = 0.0f;
    int contacts = 0;


    for (int index = axle; index < axle+2; ++index) {
        const auto* wheel = constraint_->GetWheel(index);
        if (!wheel->HasContact()) continue;

        const auto normal = toGlm(wheel->GetContactNormal());
        const auto tangent = forward - glm::dot(forward, normal) * normal;
        if (glm::dot(normal, up) < .5f) continue;
        const auto ahead = glm::normalize(tangent);
        const auto left = glm::cross(ahead, normal);
        const auto offset = toGlm(wheel->GetContactPosition() - center);
        const auto contactVelocity = (linear + glm::cross(angular, offset)) * (speed < 0.0f ? -1.0f : 1.0f);
        const float longitudinal = glm::dot(contactVelocity, ahead);
        if (longitudinal < 1.0f) continue;

        angle += std::atan2(glm::dot(contactVelocity, left), longitudinal);
        ++contacts;
    }

    return contacts > 0 ? std::optional<float>(angle / float(contacts)) : std::nullopt;
}

// The same contact estimate, key hold, opening and recovery times govern
// both vehicles. A bike opens to the bars' balanced range at this speed.
float Vehicle::keyAuthority(const DriveInput& in,float speed,float dt,float range,float normal) {
    const bool slow=std::abs(speed)<(in.asphalt ? 1.f : 10.f/3.6f);
    const auto angle=!slow && !steeringAuthority_.unlocked ? rollingAngle(speed,0) : std::nullopt;
    if (slow && wheelsOnGround()>0) steeringGrip_={};
    steeringGrip_=estimateSteeringGrip(steeringGrip_,angle,dt);
    const float precision=tapSteering(speed,spec_.wheelbase,range);
    const float ordinary=slow ? 1.f : std::min(normal,steeringGripLimit(steeringGrip_,in.steer,range,precision));
    steeringAuthority_=steeringAuthority(steeringAuthority_,in.steer,ordinary,dt);
    return steeringAuthority_.limit;
}

void Vehicle::steerCar(const DriveInput& in, float speed, float dt) {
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
        const float keyLock=keyAuthority(in,speed,dt,kMaxSteer,1.f);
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
}

void Vehicle::steerBike(const DriveInput& in, float speed, float dt) {
    // At walking pace the bars turn directly. Blend into balancing a lean
    // around 20 km/h. A brief push now leaves a little momentum on release.
    const float v = std::abs(speed);
    const float balance = glm::smoothstep(10.f / 3.6f, 24.f / 3.6f, v);
    // At one g the turn radius is v²/g. Open the rider's lean range,
    // keeping the actual steering angle small even with full authority.
    const float curvature = 9.81f * spec_.wheelbase / std::max(9.f,v*v);
    const float range = std::lerp(.86f*kMaxSteer,std::atan(curvature),balance);
    const float request=std::clamp(in.steer,-1.f,1.f);
    float input=request;
    if (in.keys) {
        // At 90–130 km/h the ordinary hold delay costs many metres.
        // Keep short taps precise, then open the lean range as the rider
        // commits. The supersport can ask for 1.05 g on its road tyres.
        const float fast=in.asphalt && !in.handbrake ? glm::smoothstep(25.f,36.f,speed) : 0.f;
        const float held=request*steeringAuthority_.direction>0.f ? float(steeringAuthority_.hold) : 0.f;
        const float pressure=fast*glm::smoothstep(kSteeringCommit,.32f,held);
        const float normal=std::lerp(1.f,std::lerp(.72f,1.f,pressure),balance);
        const float authority=keyAuthority(in,speed,dt,range,normal);
        input=std::clamp(input,-authority,authority);
        if (spec_.model==gen::Model::SuperBike) input*=1.f+.05f*fast;
    } else {
        steeringAuthority_={};
        steeringGrip_={};
    }
    const float inertia = (spec_.mass / 288.f) * (spec_.wheelbase / 1.44f);
    const float rate = (in.keys ? std::lerp(17.f, 10.5f, balance) : 17.f) / std::sqrt(inertia);
    // Exact critically damped response for a constant handlebar force over dt.
    const float delta = rider_.pressure - input;
    const float impulse = rider_.rate + rate * delta;
    const float decay = std::exp(-rate * dt);
    rider_.pressure = input + (delta + impulse * dt) * decay;
    rider_.rate = (rider_.rate - rate * impulse * dt) * decay;

    const float lean = in.keys ? std::atan(rider_.pressure) : rider_.pressure*.49f;
    rider_.lean = lean * glm::smoothstep(.5f, 6.f, v);
    const float turn = std::atan(curvature * rider_.pressure);
    float target = in.keys ? std::lerp(.86f * rider_.pressure, turn / kMaxSteer, balance)
                           : rider_.pressure * roadSteeringLimit(v, spec_.wheelbase);
    float barRate = std::lerp(5.f, 1.f, balance);
    // A sliding front contact needs enough lock to point along its travel.
    // Only the rider steering into the skid can request this extra range.
    if (rider_.slide>0.f && speed>4.f) {
        const float front=rollingAngle(speed,0).value_or(0.f);
        const float rear=rollingAngle(speed,2).value_or(0.f);
        if (front*request>0.f && rear*request>0.f) {
            // Close the extra range as either wheel lines up. Holding a
            // key through recovery then returns to the ordinary lean.
            const float error=std::min(std::abs(front),std::abs(rear));
            const float amount=glm::smoothstep(.012f,.070f,error);
            const float lock=std::min(1.f,(error+.022f)/kMaxSteer);
            target=std::lerp(target,lock*request,amount);
        }
        barRate=9.f;
    }
    const float step = barRate * dt;
    steer_ += std::clamp(target - steer_, -step, step);
}

void Vehicle::balanceBike(const DriveInput& in, float speed, float dt) {
    constexpr float hold = 1.10f, end = 1.75f;
    if (in.pitch != rider_.latched) rider_.latched = BikePitch::Neutral;
    const bool power = in.throttle >= .99f && !in.handbrake && !in.brake;
    const bool braking = serviceBrake_ && in.pitch == BikePitch::Lower;
    float& time = rider_.liftTime;
    if (time == 0.f) {
        if (in.pitch == BikePitch::Neutral || rider_.latched != BikePitch::Neutral ||
            flat_[0] || flat_[2] || wheelsOnGround()!=4 || std::abs(rider_.lean)>.22f) return;
        rider_.stoppie = in.pitch == BikePitch::Lower;
        if (rider_.stoppie ? (!braking || speed < 8.f)
                           : (!power || speed < -.25f || speed > 20.f / 3.6f)) return;
    }
    const float sign = rider_.stoppie ? -1.f : 1.f;
    const glm::vec3 forward = cur_.rot * glm::vec3(0, 0, 1);
    const float pitch = sign * std::asin(std::clamp(forward.y, -1.f, 1.f));
    if (time == 0.f) {
        if (std::abs(pitch) > .21f) return;
        rider_.latched = in.pitch;
        rider_.startPitch = pitch;
    }
    // A wheelie can be tapped. A stoppie needs continuous forward pressure
    // and braking. Start lowering the rear as the bike comes to a stop.
    const bool lower = rider_.stoppie ? (!braking || speed<4.f) : (!power || in.pitch==BikePitch::Lower);
    if (time < hold && lower) {
        const float fraction = std::min(time / .43f, 1.f);
        time = std::lerp(end - .08f, hold, fraction);
    }
    time += dt;
    const int pivot = rider_.stoppie ? 0 : 2;
    if (time >= end || !(constraint_->GetWheel(pivot)->HasContact() || constraint_->GetWheel(pivot+1)->HasContact())) {
        time = 0.f;
        return;
    }
    const float lift = glm::smoothstep(.0f, .43f, time) * (1.f - glm::smoothstep(hold, end - .08f, time));
    const float target = std::min(.44f, rider_.startPitch + .38f * lift);
    const glm::vec3 axis = cur_.rot * glm::vec3(-sign, 0, 0);
    const auto omega = toGlm(world_.bodies().GetAngularVelocity(body_));
    const float rate = glm::dot(omega, axis);
    if (rider_.stoppie && speed>1.f) {
        // With the rear airborne there is no trailing contact to keep
        // the frame aligned behind the front tyre. Counter the yaw with
        // the rider's weight and bar pressure until the rear lands.
        const auto side = cur_.rot * glm::vec3(1,0,0);
        const float slip = std::atan2(glm::dot(velocity(),side), speed);
        const float yaw = std::clamp(170.f*slip - 14.f*omega.y,-5.f,5.f);
        world_.bodies().AddTorque(body_, JPH::Vec3(0,spec_.mass*yaw,0));
    }
    // Balance about the loaded tyre. Mirror the pitch axis for front
    // braking and account for the greater load transfer under braking.
    const float arm = .5f * spec_.wheelbase;
    const float inertia = arm * arm + spec_.length * spec_.length / 12.f;
    const float support = 9.81f * (arm * std::cos(pitch) - .19f * std::sin(pitch)) - (rider_.stoppie ? 2.f : .8f);
    const float drive = support + inertia * (95.f * (target - pitch) - 17.f * rate);
    const float ease = glm::smoothstep(0.f, .14f, time) * (1.f - glm::smoothstep(end - .25f, end, time));
    const float torque = spec_.mass * std::clamp(drive, -4.f, 14.f) * ease;
    world_.bodies().AddTorque(body_, toJolt(axis * torque));
}

}
