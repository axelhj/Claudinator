#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace phys {

struct Descent {
    static constexpr float kTumble = 1.5f;
    enum class Phase { Ground, Falling, Queued, Opening, Gliding, Cut };
    Phase phase = Phase::Ground;
    float elapsed=0, yaw=0, steer=0, trim=0, fill=0, duration=0;
    float released=0, cutFill=0;
    glm::dvec3 releaseAt{};
    float releaseYaw=0;

    bool active() const { return phase!=Phase::Ground; }
    bool suspended() const { return phase==Phase::Opening || phase==Phase::Gliding; }
    float tumble() const { return std::max(0.f,1.f-elapsed/kTumble); }
    float harness() const {
        return phase==Phase::Cut ? cutFill*(1.f-glm::smoothstep(0.f,.28f,released)) : fill;
    }

    void begin(glm::vec3 velocity,glm::vec3 forward) {
        *this={};
        phase=Phase::Falling;
        const auto dir = glm::length(glm::vec2(velocity.x,velocity.z))>2.f ? velocity : forward;
        yaw=std::atan2(dir.x,-dir.z);
    }

    // Only key-down events reach here. An early pull waits for the pilot
    // to clear the aircraft. A released canopy cannot be deployed again.
    void pull(glm::dvec3 at) {
        if (phase==Phase::Falling) phase=Phase::Queued;
        else if (suspended()) {
            phase=Phase::Cut;
            releaseAt=at;
            releaseYaw=yaw;
            cutFill=fill;
            fill=0.f;
        }
    }

    glm::vec3 advance(glm::vec3 v,glm::vec2 arrows,float dt) {
        elapsed+=dt;
        if (phase==Phase::Cut) released+=dt;
        const float speed=glm::length(v);
        if (phase==Phase::Queued && elapsed+.0001f>=kTumble) {
            duration=1.f-.5f*glm::smoothstep(65.f,150.f,speed);
            phase=Phase::Opening;
        }
        if (phase==Phase::Opening) {
            fill=std::min(1.f,fill+dt/duration);
            if (fill>.9999f) fill=1.f, phase=Phase::Gliding;
        }
        // Integrate quadratic drag implicitly so even a supersonic exit
        // preserves the direction of travel. Terminal speed is about 54 m/s.
        if (phase!=Phase::Gliding) {
            v.y-=9.81f*dt;
            v/=1.f+.00335f*speed*dt;
        }
        if (!suspended()) return v;
        const float lift=glm::smoothstep(0.f,1.f,fill);
        const float response=1.f-std::exp(-5.f*dt);
        steer+=(arrows.x*lift-steer)*response;
        trim+=(arrows.y*lift-trim)*response;
        yaw+=steer*1.24f*dt;
        const float cruise=10.5f+8.f*trim;
        const float sink=5.f+trim*(trim>0 ? 3.2f : 2.45f)+1.2f*steer*steer;
        const glm::vec3 target(std::sin(yaw)*cruise,-sink,-std::cos(yaw)*cruise);
        // Line stretch arrests the initial dive. A flare can slow the
        // descent but never produces a climb or sustained hover.
        const float coupling=phase==Phase::Opening ? 9.f*lift/duration : 3.8f;
        v=glm::mix(v,target,1.f-std::exp(-coupling*dt));
        if (phase==Phase::Gliding) v.y=std::min(-2.f,v.y);
        return v;
    }
};
}
