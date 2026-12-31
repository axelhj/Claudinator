#include "police/patrols.hpp"
#include "play.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

namespace police {
namespace {
glm::dvec2 flat(glm::dvec3 p) { return {p.x,p.z}; }
float yaw(glm::dvec2 f) { return float(std::atan2(f.x,f.y)); }
}

bool Patrols::launch(Patrol& u) {
    double best=1.e10;
    for (const auto& site:p_.plan_.precincts()) {
        if (!site.headquarters) continue;
        for (int pad:{0,1}) {
            if (!p_.patrolParked(site,pad)) continue;
            const auto distance=glm::distance(player_,site.pad(pad));
            if (distance>=best) continue;
            best=distance;
            u.pad={site.seed,pad};
            u.home=site.pad(pad);
            u.heading=site.front;
        }
    }
    const auto angle=double(u.id%628)/100.;
    if (best>=1.e10) {
        // A sparse planning window can have no headquarters of its own.
        u.pad={0,u.slot};
        u.home=player_+glm::dvec3(std::sin(angle)*1900.,120.,std::cos(angle)*1900.);
        best=1900.;
    }
    u.at=u.home;
    p_.duty_.hangar.deploy(u.pad,true);
    if (best>1200. || scripted_) {
        const auto inbound=glm::normalize(flat(player_)-flat(u.home)+glm::dvec2(.01,0));
        u.heading=inbound;
        const double range=scripted_ ? 45. : 1080.;
        u.at=player_+glm::dvec3(-inbound.x*range,scripted_ ? 40. : 110.,-inbound.y*range);
        u.velocity=glm::dvec3(inbound.x,0,inbound.y)*(scripted_ ? 5. : 42.);
    }
    const auto spec=gen::craftSpec(gen::Craft::PoliceHeli);
    JPH::BodyCreationSettings body(new JPH::BoxShape(phys::toJolt(spec.hullHalf)),
        phys::toJoltPos(u.at+glm::dvec3(spec.hullCentre)),JPH::Quat::sIdentity(),
        JPH::EMotionType::Kinematic,phys::layers::kMoving);
    body.mUserData=phys::tag::kAircraft | phys::tag::kPatrol;
    u.aircraft=p_.world_.bodies().CreateAndAddBody(body,JPH::EActivation::DontActivate);
    return true;
}

void Patrols::fly(Patrol& u,float dt) {
    if (u.disabled) return;
    if (u.slot>=airLimit(p_.duty_.record.wanted().level) || (!u.spotted && u.expires<=now())) {
        u.returning=true;
        u.spotted=false;
    }
    const auto s=double(dt);
    const auto here=flat(u.at);
    const auto angle=now()*.22+double(u.slot)*3.141593;
    const auto centre=u.spotted ? flat(player_) : u.goal;
    const double height=u.slot==0 ? 49. : 68.;
    const auto aim=u.returning ? flat(u.home) : centre+glm::dvec2(std::cos(angle),std::sin(angle))*37.;
    const auto delta=aim-here;
    const double span=glm::length(delta);
    const auto forward=delta/std::max(span,.01);
    const double target=u.returning ? u.home.y : u.spotted ? player_.y : p_.plan_.island().ground(centre);
    const double base=p_.plan_.island().ground(here);
    const bool landing=u.returning && span<5.;
    double altitude=landing ? target : std::max(target+height,base+height);
    if (!landing && p_.loaded(here)) {
        const auto ahead=here+forward*std::min(span,glm::length(u.velocity)*2.+8.);
        for (const auto& q:{here,ahead}) {
            const auto roof=p_.world_.groundBelow(q.x,q.y,float(base+400.),float(base));
            altitude=std::max(altitude,roof+14.);
        }
    }
    const double lift=std::clamp((altitude-u.at.y)*1.25,-8.,12.);
    const double speed=u.at.y<altitude-33. ? 0. : std::min(span*.75,44.);
    const auto want=glm::dvec3(forward.x*speed,lift,forward.y*speed);
    const auto change=want-u.velocity;
    u.velocity+=change*std::min(1.,s*10./std::max(.01,glm::length(change)));
    u.at+=s*u.velocity;
    if (glm::length(forward)>.5 && speed>1.) {
        const float turn=std::clamp(FollowCamera::wrap(yaw(forward)-yaw(u.heading)),-dt*1.6f,dt*1.6f);
        const auto a=yaw(u.heading)+turn;
        u.heading={std::sin(a),std::cos(a)};
    }
    u.rotor=std::fmod(u.rotor+dt*32.f,6.283185f);
    const auto pose=JPH::Quat::sRotation(JPH::Vec3::sAxisY(),yaw(u.heading));
    const auto centreOffset=phys::toGlm(pose*phys::toJolt(gen::craftSpec(gen::Craft::PoliceHeli).hullCentre));
    p_.world_.bodies().SetPositionAndRotation(u.aircraft,phys::toJoltPos(u.at+glm::dvec3(centreOffset)),
                                             pose,JPH::EActivation::DontActivate);
}

void Patrols::aircraft(std::vector<AircraftDraw>& out) const {
    for (const auto& u:units_) {
        if (!u.air() || u.disabled) continue;
        auto& d=out.emplace_back();
        d.origin=u.at;
        d.craft=gen::Craft::PoliceHeli;
        const auto axis=glm::vec3(0,1,0);
        const float pitch=float(.0025*glm::length(flat(u.velocity)));
        const auto body=glm::rotate(glm::rotate(glm::mat4(1),yaw(u.heading),axis),pitch,glm::vec3(1,0,0));
        d.joints.fill(body);
        const auto hub=gen::craftSpec(d.craft).prop;
        d.joints[1]=glm::translate(glm::rotate(glm::translate(body,hub),u.rotor,axis),-hub);
    }
}

}
