#include "aircraft.hpp"
#include "fire.hpp"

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
    constexpr float linear = .01f, cruiseTilt = .5f;
    const float cd = (kG * std::tan(cruiseTilt) - linear * spec_.vMax) / (spec_.vMax * spec_.vMax);
    const auto drag = [&](glm::vec3 speed) { return speed * (linear + cd * glm::length(speed)); };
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
        const float groundKmh = glm::length(horizontal) * 3.6f;
        const float yawScale = glm::mix(.35f, .60f, glm::smoothstep(4.f, 20.f, groundKmh));
        target = {-in_.pitch * spec_.pitchRate * rate, -in_.rudder * spec_.yawRate * yawScale, in_.roll * spec_.rollRate * rate};
        const auto fall = glm::cross(glm::conjugate(q) * glm::vec3(0,1,0),glm::vec3(0,1,0));
        target += fall * (.14f * glm::smoothstep(.04f,.16f,glm::length(fall)));
        if (settled) thrust = kG * glm::mix(.74f,-.12f,std::max(0.f,-command));
        else if (command < 0 && upright > .94f) {
            const float room = float(cur_.pos.y) - groundAt(cur_.pos);
            const float limit = .6f + std::sqrt(6.6f * std::max(0.f,room-.6f));
            thrust = std::max(thrust, std::min(kG+raise,kG+resistance-2.f*(v.y+limit)));
        }
    }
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

namespace {
float distanceToDisc(glm::vec3 d,glm::vec3 normal) {
    const float h=glm::dot(d,normal);
    const float over=std::max(0.f,glm::length(d-h*normal)-gen::kRotorRadius);
    return std::sqrt(h*h+over*over);
}

float treeDistance(glm::vec3 root,glm::vec3 normal,float low,float high) {
    const auto dist=[&](float h){return distanceToDisc(root+glm::vec3(0,h,0),normal);};
    if (std::abs(normal.y)>.99999f) return dist(std::clamp(-root.y,low,high));
    for (int i=0;i<15;++i) {
        const float a=std::lerp(low,high,1.f/3.f), b=std::lerp(low,high,2.f/3.f);
        if (dist(a)<dist(b)) high=b;
        else low=a;
    }
    return dist((low+high)*.5f);
}
}

void Aircraft::rotorTrees(const fire::Scene& trees) {
    const auto hub=worldPoint(spec_.prop);
    const auto start=prev_.pos+glm::dvec3(prev_.rot*spec_.prop);
    const auto delta=glm::vec3(hub-start);
    const auto axis=cur_.rot*glm::vec3(0,1,0), previous=prev_.rot*glm::vec3(0,1,0);
    const float travel=glm::length(delta)+gen::kRotorRadius*glm::distance(previous,axis);
    const int steps=std::clamp(int(std::ceil(travel/.18f)),1,64);
    const double extent=gen::kRotorRadius+16.+travel;
    const auto lo=grid::cellAt(hub.x-extent,hub.z-extent), hi=grid::cellAt(hub.x+extent,hub.z+extent);
    float drag=0;
    for (int x=lo.x;x<=hi.x;++x) for (int z=lo.z;z<=hi.z;++z) {
        const grid::CellCoord cell{x,z};
        const auto* grove=trees.grove(cell);
        if (!grove) continue;
        const auto o=grid::cellOrigin(cell);
        const auto local=glm::vec3(start-glm::dvec3(o.x,0,o.y));
        const auto* damage=trees.changes(cell);
        for (const auto& t:*grove) {
            if (t.shrub()) continue;
            const auto root=t.base-local;
            const float broad=gen::kRotorRadius+travel;
            const float reach=broad+std::max(t.radius,t.crown);
            if (root.x*root.x+root.z*root.z>reach*reach || root.y>broad || root.y+t.tip()<-broad) continue;
            if (damage && (damage->missing(t.base) || damage->cut(t.base,1.45f))) continue;
            const bool bare=damage && std::any_of(damage->trees.begin(),damage->trees.end(),
                [&](const auto& burnt){return burnt.base==t.base;});
            const float top=bare ? t.height : t.tip();
            const float radius=std::min(t.crown,.5f*(top-.8f*t.height));
            for (int i=0;i<=steps;++i) {
                const float f=float(i)/float(steps);
                const auto n=glm::normalize(glm::mix(previous,axis,f));
                const auto d=root-f*delta;
                if (treeDistance(d,n,0,top)<=t.radius+.025f) {
                    // A solid strike stops the blades. A stationary rotor
                    // blocked while starting cannot spool up through a trunk.
                    if (throttle_>.15f) crashed_=true;
                    throttle_=0.f;
                    hold_.active=false;
                    return;
                }
                if (bare || radius<=0.f) continue;
                const float depth=radius-treeDistance(d,n,.8f*t.height+radius,top-radius);
                if (depth>0.f) drag=std::max(drag,glm::smoothstep(0.f,radius,depth)+.15f);
            }
        }
    }
    if (drag>0.f) {
        throttle_*=std::exp(-(.54f+1.05f*drag)*World::kStep);
        if (throttle_<.88f) hold_.active=false;
    }
}
}
