#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace phys {

inline glm::vec2 descentArrows(bool left,bool right,bool up,bool down) {
    return {float(right)-float(left),float(up)-float(down)};
}

struct Descent {
    static constexpr float kTumble = 1.5f;
    enum class Phase { Ground, Falling, Queued, Opening, Gliding, Cut };
    Phase phase = Phase::Ground;
    float elapsed=0, yaw=0, steer=0, trim=0, fill=0, duration=0;
    float released=0, cutFill=0, diveTime=0;
    glm::dvec3 releaseAt{};
    float releaseYaw=0;

    bool active() const { return phase!=Phase::Ground; }
    bool suspended() const { return phase==Phase::Opening || phase==Phase::Gliding; }
    float tumble() const { return std::max(0.f,1.f-elapsed/kTumble); }
    float canopyDive() const { return glm::smoothstep(.85f,4.f,diveTime); }
    float tuck() const { return std::max(trim,0.f)*(1.f-harness()); }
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

    // No thrust. A head-down tuck sheds vertical drag while the body
    // presents more area broadside. Small corrections need moving air.
    glm::vec3 freefall(glm::vec3 v,glm::vec2 arrows,float dt,float speed) {
        const float control=glm::smoothstep(kTumble,kTumble+.45f,elapsed)*(1.f-harness());
        const float response=1.f-std::exp(-2.2f*dt);
        steer+=(arrows.x*control-steer)*response;
        trim+=(arrows.y*control-trim)*response;
        const float authority=control*glm::smoothstep(3.f,28.f,speed);
        yaw+=steer*.62f*authority*dt;
        const glm::vec2 forward(std::sin(yaw),-std::cos(yaw));
        const glm::vec2 right(-forward.y,forward.x);
        const auto drift=(right*steer+forward*trim)*(1.65f*authority*dt);
        const float vertical=.00335f-.00185f*tuck()+.00125f*std::max(0.f,-trim);
        const float broadside=.00335f+.0028f*tuck();
        // Implicit quadratic drag keeps the aircraft exit momentum stable
        // even at supersonic speeds. Belly-down terminal speed is 54 m/s.
        v.y=(v.y-9.81f*dt)/(1.f+vertical*speed*dt);
        v.x=(v.x+drift.x)/(1.f+broadside*speed*dt);
        v.z=(v.z+drift.y)/(1.f+broadside*speed*dt);
        return v;
    }

    glm::vec3 advance(glm::vec3 v,glm::vec2 arrows,float dt,glm::vec2 wind={}) {
        const glm::vec3 current(wind.x,0.f,wind.y);
        v-=current;
        arrows=glm::clamp(arrows,-1.f,1.f);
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
        if (!suspended()) return current+freefall(v,arrows,dt,speed);
        if (phase==Phase::Opening) {
            v.y-=9.81f*dt;
            v/=1.f+.00335f*speed*dt;
        }
        const float lift=glm::smoothstep(0.f,1.f,fill);
        const float response=1.f-std::exp(-5.f*dt);
        steer+=(arrows.x*lift-steer)*response;
        trim+=(arrows.y*lift-trim)*response;
        // Brief forward input trims the glide for landing. Holding it
        // after inflation tips the wing into a steep dive. At 19 m/s
        // forward and 66.3 m/s down, a tailwind brings it to 250 km/h.
        const bool held=phase==Phase::Gliding && arrows.y>.9f;
        diveTime=std::clamp(diveTime+dt*(held ? 1.f : -4.f),0.f,4.f);
        const float dive=canopyDive();
        yaw+=steer*glm::mix(1.24f,.43f,dive)*dt;
        const float cruise=glm::mix(10.5f+8.f*trim,19.f,dive);
        const float sink=glm::mix(5.f+trim*(trim>0 ? 3.2f : 2.45f)+1.2f*steer*steer,66.3f,dive);
        const glm::vec3 target(std::sin(yaw)*cruise,-sink,-std::cos(yaw)*cruise);
        // Line stretch arrests the initial dive. A flare can slow the
        // descent but never produces a climb or sustained hover.
        const float coupling=phase==Phase::Opening ? 9.f*lift/duration : 3.8f;
        auto next=glm::mix(v,target,1.f-std::exp(-coupling*dt));
        if (phase==Phase::Gliding) {
            // Gravity limits the dive. Allow time and height to recover
            // from speed even if the pilot immediately pulls both brakes.
            next.y=std::min(-2.f,std::clamp(next.y,v.y-9.81f*dt,v.y+28.f*dt));
        }
        return current+next;
    }
};
}
