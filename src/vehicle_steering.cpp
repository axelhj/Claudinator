#include "vehicle.hpp"

namespace phys {

std::optional<float> Vehicle::frontRollingAngle(float speed) const {
    const auto& bodies = world_.bodies();
    const auto center = bodies.GetCenterOfMassPosition(body_);
    const glm::vec3 linear = velocity();
    const glm::vec3 angular = toGlm(bodies.GetAngularVelocity(body_));
    const glm::vec3 forward = cur_.rot * glm::vec3(0, 0, 1);
    const glm::vec3 up = cur_.rot * glm::vec3(0, 1, 0);
    float angle = 0.0f;
    int contacts = 0;


    for (JPH::uint index = 0; index < 2; ++index) {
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
}

void Vehicle::steerBike(const DriveInput& in, float speed, float dt) {
    // At walking pace the bars turn directly. Blend into balancing a lean
    // around 20 km/h. A brief push now leaves a little momentum on release.
    const float v = std::abs(speed);
    const float balance = glm::smoothstep(10.f / 3.6f, 24.f / 3.6f, v);
    const float input = std::clamp(in.steer, -1.f, 1.f);
    const float inertia = (spec_.mass / 288.f) * (spec_.wheelbase / 1.44f);
    const float rate = (in.keys ? std::lerp(17.f, 8.5f, balance) : 17.f) / std::sqrt(inertia);
    // Exact critically damped response for a constant handlebar force over dt.
    const float delta = rider_.pressure - input;
    const float impulse = rider_.rate + rate * delta;
    const float decay = std::exp(-rate * dt);
    rider_.pressure = input + (delta + impulse * dt) * decay;
    rider_.rate = (rider_.rate - rate * impulse * dt) * decay;

    const float lean = rider_.pressure * (in.asphalt ? .49f : .39f);
    rider_.lean = lean * glm::smoothstep(.5f, 6.f, v);
    // tan(lean) = v² / (g R). A sustained key press never unlocks the
    // car's full-lock steering at speed. Lane followers supply analogue lock.
    const float turn = std::atan(9.81f * spec_.wheelbase * std::tan(lean) / std::max(9.f, v * v));
    const float target = in.keys ? std::lerp(.86f * rider_.pressure, turn / kMaxSteer, balance)
                                 : rider_.pressure * roadSteeringLimit(v, spec_.wheelbase);
    const float step = std::lerp(5.f, 1.f, balance) * dt;
    steer_ += std::clamp(target - steer_, -step, step);
}

void Vehicle::balanceBike(const DriveInput& in, float speed, float dt) {
    constexpr float hold = 1.10f, end = 1.75f;
    if (in.pitch != BikePitch::Lift) rider_.latched = false;
    const bool power = in.throttle >= .99f && !in.handbrake && !in.brake && !flat_[0] && !flat_[2];
    float& time = rider_.wheelie;
    if (time == 0.f && (!power || in.pitch != BikePitch::Lift || rider_.latched ||
                        speed < -.25f || speed > 20.f / 3.6f || wheelsOnGround() != 4)) return;

    const glm::vec3 forward = cur_.rot * glm::vec3(0, 0, 1);
    const float pitch = std::asin(std::clamp(forward.y, -1.f, 1.f));
    if (time == 0.f) {
        if (std::abs(pitch) > .21f || std::abs(rider_.lean) > .22f) return;
        rider_.latched = true;
        rider_.startPitch = pitch;
    }
    // A tap initiates one assisted lift. Up, brakes or easing off the
    // throttle set the front down early. Never torque a bike in free fall.
    if (time < hold && (!power || in.pitch == BikePitch::Lower)) {
        const float fraction = std::min(time / .43f, 1.f);
        time = std::lerp(end - .08f, hold, fraction);
    }
    time += dt;
    if (time >= end || !(constraint_->GetWheel(2)->HasContact() || constraint_->GetWheel(3)->HasContact())) {
        time = 0.f;
        return;
    }
    const float lift = glm::smoothstep(.0f, .43f, time) * (1.f - glm::smoothstep(hold, end - .08f, time));
    const float target = std::min(.44f, rider_.startPitch + .38f * lift);
    const glm::vec3 axis = cur_.rot * glm::vec3(-1, 0, 0);
    const float rate = glm::dot(toGlm(world_.bodies().GetAngularVelocity(body_)), axis);
    // React against the rear tyre. Balance gravity about its contact and
    // damp pitch velocity so the front tyre rolls back onto the road.
    const float arm = .5f * spec_.wheelbase;
    const float inertia = arm * arm + spec_.length * spec_.length / 12.f;
    const float support = 9.81f * (arm * std::cos(pitch) - .19f * std::sin(pitch)) - .8f;
    const float drive = support + inertia * (95.f * (target - pitch) - 17.f * rate);
    const float ease = glm::smoothstep(0.f, .14f, time) * (1.f - glm::smoothstep(end - .25f, end, time));
    const float torque = spec_.mass * std::clamp(drive, -4.f, 14.f) * ease;
    world_.bodies().AddTorque(body_, toJolt(axis * torque));
}

}
