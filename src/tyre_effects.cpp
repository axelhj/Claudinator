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

void Particles::tyreSmoke(glm::dvec3 at,glm::vec3 velocity,float strength,float heat,glm::vec3 forward,bool dirt) {
    if (p_.size()>=kMax/2) return;
    const float flow=glm::smoothstep(.15f,.95f,heat);
    const float spread=.14f+.74f*heat;
    // Eject smoke behind the tread even when the chassis is stationary.
    // Cool wisps should barely follow the vehicle or the prevailing wind.
    glm::vec3 wake(rng_.uniform(-spread,spread),0,rng_.uniform(-spread,spread));
    wake+=.006f*velocity-1.5f*spread*flow*forward;
    const float lift=heat*rng_.uniform(.73f,1.08f);
    const float rise=1.f-.30f*flow;
    wake.y=(rng_.uniform(.36f,.51f)+lift)*rise;
    const float phase=rng_.uniform(0.f,6.28f);
    if (dirt) {
        // Negative phase selects brown soil in the dust shader. Zero mass
        // keeps these small puffs out of building collapse dust banks.
        p_.push_back({.pos=at+glm::dvec3(0,.14,0),.vel=wake-forward,
                      .life=rng_.uniform(1.45f,1.85f)+heat,.size=.51f,.grow=1.74f+heat,
                      .shade=.63f*strength,.kind=Kind::Dust,.phase=-1.f-phase,.surface=at.y});
        return;
    }
    // Give the hottest smoke time to reach the seven-metre ceiling
    // at its lower rise speed. Cool wisps still disperse quickly.
    const float life=rng_.uniform(1.15f,1.45f)+2.5f*heat+.91f*flow*flow;
    p_.push_back({.pos=at+glm::dvec3(0,.08,0),.vel=wake,
                  .life=life,.size=.27f+.22f*strength,
                  .grow=1.25f+1.5f*heat,.shade=strength,.kind=Kind::TyreSmoke,
                  .phase=phase+8.f*std::round(255.f*heat),.surface=at.y+7.,.lift=(.32f+lift)*rise});
}

} // namespace fx

void phys::Vehicle::tyreEffects(fx::Particles* effects,glm::vec3 linear) {
    // Heat is local to each tyre. Cool it even when the contact, pedal
    // or effect stream goes away. A trace only spans consecutive samples.
    for (auto& heat:tyreHeat_) heat=std::max(0.f,heat-World::kStep*.135f);
    const bool freight=spec_.model==gen::Model::Semi || spec_.model==gen::Model::FreightTrailer;
    if ((!paved_ && !(burnout_ && bareGround_)) || world_.ice.winter || !world_.bodies().IsActive(body_)) {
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
        float slip=0.f,lock=0.f;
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
            slip=std::max({slip,longitudinal,lateral});
            lock=std::max(lock,.88f*std::abs(forward)-std::abs(tread));
            if (!effects) continue;
            // A cylinder cast may report either edge of a flat tread. Centre
            // the trail on the wheel, preserving the actual contact plane.
            const auto contact=fromJoltPos(wheel->GetContactPosition());
            const auto mount=prev_.pos+glm::dvec3(prev_.rot*toGlm(wheelSettings_[j]->mPosition));
            const glm::dvec3 across=toGlm(wheel->GetContactLateral());
            position+=contact+across*glm::dot(mount-contact,across);
            velocity+=v;
            normal+=n;
            ++contacts;
        }
        // The pedal can briefly lock a wheel even on a cold car. Wait for
        // heat before depositing rubber. Handbrake slides and burnouts
        // depend on sustained contact slip instead.
        const float intensity=glm::smoothstep(1.15f,6.f,slip);
        // A locked tread heats one patch continuously. A rolling tyre
        // spreads the work over its circumference, even at full throttle.
        const bool braking=serviceBrake_ && !burnout_;
        const float sliding=burnout_ ? slip : lock;
        const float rate=glm::smoothstep(1.15f,6.f,sliding)*(.81f+.38f*std::min(sliding/24.f,1.f)
                         +1.4f*glm::smoothstep(32.f,57.f,sliding));
        auto& temperature=tyreHeat_[i];
        if (paved_) temperature=std::min(4.f,temperature+World::kStep*rate*(freight?1.55f:1.f));
        if (!effects || intensity<.04f || (burnout_ && i<2) || (braking && temperature<1.21f)) {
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
        }
        trace.slipTime=braking ? 0.f : std::min(5.f,trace.slipTime+World::kStep*intensity);
        if (!burnout_ && !braking && trace.slipTime<.10f) {
            trace.last=trace.previous=position;
            continue;
        }
        if (!paved_) trace.last=position;
        else if (gap>(burnout_ ? .12f : .38f)) {
            effects->skid(trace.last,position,normal,2.f*spec_.wheelHalfWidth,intensity);
            trace.last=position;
            trace.patch=4.f;
        } else if (burnout_ && (trace.patch-=World::kStep)<=0.f) {
            // Refresh a single footprint before it fades, even against a wall.
            const auto across=cur_.rot*glm::vec3(1,0,0);
            const glm::dvec3 half=.10*glm::dvec3(glm::normalize(glm::cross(across,normal)));
            effects->skid(position-half,position+half,normal,2.f*spec_.wheelHalfWidth,intensity);
            trace.patch=4.f;
        }
        // Use total engine output, independent of mass and limiter cuts.
        const float watts=.9f*spec_.torqueNm*spec_.maxRpm*(glm::two_pi<float>()/60.f);
        const float power=std::sqrt(std::min(1.f,watts/390000.f));
        float heat=glm::smoothstep(.2f,5.f,trace.slipTime)*(.25f+.75f*power);
        float strength=intensity*(.72f+.28f*power), density=1.f;
        if (braking) {
            const float hot=glm::smoothstep(1.65f,1.87f,temperature);
            const float extra=glm::smoothstep(1.98f,freight?3.55f:2.55f,temperature);
            heat=(freight?.87f:.28f)*extra;
            strength=intensity*hot*(.24f+(freight?.69f:.29f)*extra);
            density=hot*(.21f+(freight?.68f:.26f)*extra);
        } else if (!burnout_) heat=std::min(heat,.22f);
        else if (gen::isFormula(spec_.model)) density+=2.f*glm::smoothstep(.25f,1.f,heat);
        // Overlap small volumes along the contact path, including between
        // physics ticks. Keep a low rate for stationary wheelspin.
        const float distance=float(glm::distance(position,trace.previous));
        const float count=std::clamp(distance/.22f,burnout_ ? .36f : .2f,3.f)*std::sqrt(intensity);
        const float emitted=count*density;
        trace.smoke+=emitted;
        while (trace.smoke>=1.f) {
            trace.smoke-=1.f;
            const auto at=glm::mix(position,trace.previous,double(trace.smoke/emitted));
            effects->tyreSmoke(at,velocity,strength,heat,cur_.rot*glm::vec3(0,0,1),!paved_);
        }
        trace.previous=position;
    }
}
