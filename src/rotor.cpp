#include "aircraft.hpp"

#include <algorithm>
#include <cmath>

namespace phys {

void Aircraft::rotor() {
    constexpr float kG = 9.81f;
    auto& bi = world_.bodies();
    const auto q = cur_.rot;
    const auto up = q * glm::vec3(0,1,0);
    const auto v = velocity();
    const glm::vec3 horizontal(v.x,0,v.z);
    const float upright = std::max(0.f,up.y);
    // Force per unit mass. At the existing cruise speed, a 0.5 rad tilt
    // and enough collective to stay level exactly balance the air drag.
    constexpr float linear = .01f, cruiseTilt = .5f;
    const float cd = (kG * std::tan(cruiseTilt) - linear * spec_.vMax) / (spec_.vMax * spec_.vMax);
    const auto drag = [&](glm::vec3 speed) { return speed * (linear + cd * glm::length(speed)); };
    // Skids and rotor disc present less area in an edge-on dive.
    constexpr float climb = 1.35f, descent = .50f, verticalCd = .006f;
    constexpr float raise = kHeliClimb * (climb + verticalCd * kHeliClimb);
    constexpr float lower = kHeliSink * (descent + verticalCd * kHeliSink);
    const float resistance = v.y * ((v.y > 0 ? climb : descent) * upright * upright + verticalCd * std::abs(v.y));
    const auto acceleration = drag(horizontal) + glm::vec3(0,resistance,0);

    const float command = collective_ * 2.f - 1.f;
    const bool settled = wheels_ && command <= .02f;
    float thrust = kG + command * (command > 0 ? raise : lower);
    glm::vec3 target;
    if (hold_.active && !wheels_) {
        // Retain the ground velocity vector, even in sideways flight.
        // Height is measured from sea level so hills do not cause pitch changes.
        auto correction = (hold_.velocity - horizontal) * .92f;
        correction *= std::min(1.f, 6.f / std::max(.01f,glm::length(correction)));
        const float heightError = float(hold_.height - cur_.pos.y);
        const float vertical = kG + std::clamp(1.7f * heightError - 2.3f * v.y, -6.f, 9.f);
        auto demand = correction + acceleration + glm::vec3(0,vertical,0);
        // A fast descent can supply all the required lift through drag.
        // Keep the requested disc direction upright during recovery.
        demand.y = std::max(1.f,demand.y);
        const auto tilt = glm::cross(up, glm::normalize(demand));
        const auto f = forward();
        const float yaw = std::remainder(hold_.heading - std::atan2(f.x,f.z), 6.2831853f);
        const glm::vec3 limit(spec_.pitchRate,spec_.yawRate,spec_.rollRate);
        target = glm::clamp(glm::conjugate(q) * (tilt * 3.2f + glm::vec3(0,2.4f*yaw,0)), -limit, limit);
        thrust = std::clamp(demand.y / std::max(.48f, upright), 0.f, kG + raise);
        collective_ = std::clamp(.5f + .5f * (thrust-kG) / (thrust > kG ? raise : lower), 0.f, 1.f);
    } else {
        const float rate = (1.f + .22f * (1.f-upright)) * (in_.aerobatic ? 1.25f : 1.f);
        // Keep fine pedal control in a hover, including vertical takeoff and descent.
        const float groundKmh = glm::length(horizontal) * 3.6f;
        const float yawScale = glm::mix(.35f, .60f, glm::smoothstep(4.f, 20.f, groundKmh));
        target = {-in_.pitch * spec_.pitchRate * rate, -in_.rudder * spec_.yawRate * yawScale, in_.roll * spec_.rollRate * rate};
        // A bank or pitch left uncorrected deepens with the same sign on
        // either axis. Ignore tiny skid angles on departure from a pad.
        const auto fall = glm::cross(glm::conjugate(q) * glm::vec3(0,1,0),glm::vec3(0,1,0));
        target += fall * (.14f * glm::smoothstep(.04f,.16f,glm::length(fall)));
        // Neutral leaves weight on the skids. Full down collective
        // adds 12% of the craft's weight, only after contact.
        if (settled) thrust = kG * glm::mix(.74f,-.12f,std::max(0.f,-command));
        else if (command < 0 && upright > .94f) {
            const float room = float(cur_.pos.y) - groundAt(cur_.pos);
            const float limit = .6f + std::sqrt(6.6f * std::max(0.f,room-.6f));
            thrust = std::max(thrust, std::min(kG+raise,kG+resistance-2.f*(v.y+limit)));
        }
    }
    // Don't convert residual bank into sustained thrust along the pad.
    const auto axis = settled ? glm::vec3(0,1,0) : up;
    const auto force = (axis * (thrust * throttle_ * throttle_) - acceleration) * spec_.mass;
    bi.AddForce(body_,toJolt(force));
    if (wheels_) return;

    auto w = glm::conjugate(q) * toGlm(bi.GetAngularVelocity(body_));
    const float cyclic = hold_.active ? 9.f : 7.8f;
    const float yaw = hold_.active || std::abs(in_.rudder) > .01f ? 7.f : 1.35f;
    w += (target - w) * glm::vec3(cyclic,yaw,cyclic) * World::kStep;
    bi.SetAngularVelocity(body_,toJolt(q * w));
}

}
