#include "vehicle.hpp"
#include "fx/particles.hpp"

namespace fx {

void Particles::skid(glm::dvec3 from,glm::dvec3 to,glm::vec3 normal,float width,float strength) {
    // Leave room for short-lived smoke and impacts even in a long slide.
    if (p_.size()>=kMax/3) return;
    const glm::vec3 span(to-from);
    const auto side=glm::normalize(glm::cross(normal,span));
    // Stationary ribbon. Store the end-to-end span in the motion field
    // and the crossfall in phase so the two edges follow the pavement.
    p_.push_back({.pos=.5*(from+to)+.016*glm::dvec3(normal),.vel=span,.life=9.f,
                  .size=width,.shade=strength,.kind=Kind::Skid,.phase=side.y});
}

void Particles::tyreSmoke(glm::dvec3 at,glm::vec3 velocity,float strength) {
    if (p_.size()>=kMax/2) return;
    const glm::vec3 wake(rng_.uniform(-.14f,.14f),rng_.uniform(.36f,.51f),rng_.uniform(-.14f,.14f));
    p_.push_back({.pos=at+glm::dvec3(0,.08,0),.vel=.11f*velocity+wake,
                  .life=rng_.uniform(1.15f,1.45f),.size=.27f+.22f*strength,.grow=1.25f,
                  .shade=strength,.kind=Kind::TyreSmoke,.phase=rng_.uniform(0.f,6.28f)});
}

} // namespace fx

void phys::Vehicle::tyreEffects(fx::Particles& effects,glm::vec3 linear) {
    if (!paved_ || world_.ice.winter || !world_.bodies().IsActive(body_)) {
        traces_={};
        return;
    }
    const auto centre=world_.bodies().GetCenterOfMassPosition(body_);
    const auto angular=toGlm(world_.bodies().GetAngularVelocity(body_));
    // Motorcycle suspension has two contact probes for one physical tyre.
    const int stride=gen::isBike(spec_.model) ? 2 : 1;
    for (int i=0;i<4;i+=stride) {
        auto& trace=traces_[i];
        glm::dvec3 position{};
        glm::vec3 normal{},velocity{};
        float intensity=0.f;
        int contacts=0;
        for (int j=i;j<i+stride;++j) {
            const auto* wheel=constraint_->GetWheel(j);
            if (!wheel->HasContact() || flat_[j]) continue;
            const auto n=toGlm(wheel->GetContactNormal());
            if (n.y<.6f) continue;
            const auto v=linear+glm::cross(angular,toGlm(wheel->GetContactPosition()-centre));
            const float forward=glm::dot(v,toGlm(wheel->GetContactLongitudinal()));
            const float sideways=glm::dot(v,toGlm(wheel->GetContactLateral()));
            const float tread=wheel->GetAngularVelocity()*spec_.wheelR;
            // Keep normal rolling slip and a small cornering angle clear.
            const float longitudinal=std::abs(tread-forward)-.12f*std::abs(forward);
            const float lateral=std::abs(sideways)-.075f*std::abs(forward);
            intensity=std::max(intensity,glm::smoothstep(1.15f,6.f,std::max(longitudinal,lateral)));
            position+=fromJoltPos(wheel->GetContactPosition());
            velocity+=v;
            normal+=n;
            ++contacts;
        }
        if (intensity<.04f) {
            trace={};
            continue;
        }
        position/=double(contacts);
        velocity/=float(contacts);
        normal=glm::normalize(normal);
        const glm::vec3 span(position-trace.last);
        const float gap=glm::length(span);
        if (!trace.active || gap>2.5f || std::abs(glm::dot(normal,span))>.17f) {
            // The drivetrain can briefly overshoot for a tick as the
            // throttle shuts. Only sustained slip should leave a trace.
            trace={.last=position,.previous=position,.active=true};
            continue;
        } else if (gap>.38f) {
            effects.skid(trace.last,position,normal,2.f*spec_.wheelHalfWidth,intensity);
            trace.last=position;
        }
        // Overlap small volumes along the contact path, including between
        // physics ticks. Keep a low rate for stationary wheelspin.
        const float distance=float(glm::distance(position,trace.previous));
        const float count=std::clamp(distance/.22f,.2f,3.f)*std::sqrt(intensity);
        trace.smoke+=count;
        while (trace.smoke>=1.f) {
            trace.smoke-=1.f;
            const auto at=glm::mix(position,trace.previous,double(trace.smoke/count));
            effects.tyreSmoke(at,velocity,intensity);
        }
        trace.previous=position;
    }
}
