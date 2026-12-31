#include "police/patrols.hpp"
#include "police/approach.hpp"
#include "play.hpp"
#include "crowd/clearance.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <glm/gtc/matrix_transform.hpp>

namespace police {
namespace {
constexpr glm::dvec3 centre(0,.85,0);

bool struck(glm::dvec3 at,const traffic::Obstacle& car) {
    if (!traffic::sameLevel(float(at.y),car.y) || glm::length(car.vel)<3.f) return false;
    const auto d=glm::vec2(at.x,at.z)-car.pos;
    const auto side=glm::vec2(car.forward.y,-car.forward.x);
    return std::abs(glm::dot(d,car.forward))<car.halfLength+.26f && std::abs(glm::dot(d,side))<car.halfWidth+.26f;
}
}

Officer::Officer(phys::World& w,const anim::Rig& rig,int variant,glm::dvec3 at,float angle,std::uint64_t id)
    :world(w),look(variant),animator(rig),feet(at),yaw(angle) {
    JPH::BodyCreationSettings settings(new JPH::CapsuleShape(.6f,.25f),phys::toJoltPos(feet+centre),
                                      JPH::Quat::sIdentity(),JPH::EMotionType::Kinematic,phys::layers::kPeople);
    settings.mUserData=phys::tag::kPerson | phys::tag::kPatrol | std::uint32_t(id);
    body=world.bodies().CreateAndAddBody(settings,JPH::EActivation::DontActivate);
    weapon=look==People::kScram ? weapons::Id::Compact : weapons::Id::Pistol;
    nextShot=.8f+float(rng::hash(id,0xF5)%90)*.01f;
    animator.update({},.15f);
}

Officer::~Officer() {
    if (!body.IsInvalid()) world.remove({body});
}

void Officer::fall(const People& people,glm::vec3 impulse) {
    if (doll) return;
    auto& rig=people.rig(look);
    auto nodes=anim::globals(rig,animator.pose());
    const auto turn=glm::rotate(glm::mat4(1),-yaw,glm::vec3(0,1,0));
    for (auto& m:nodes) m=turn*m;
    world.remove({body});
    body=JPH::BodyID();
    aiming=false;
    doll=std::make_unique<phys::Ragdoll>(world,rig,people.look(look).build,nodes,impulse,
                                         phys::tag::kLimb | phys::tag::kPatrol,feet);
}

void Officer::move(glm::dvec3 target,float speed,bool engage,float dt) {
    if (doll) return;
    const auto delta=target-feet;
    const glm::dvec2 flat(delta.x,delta.z);
    const auto d=glm::length(flat);
    const glm::dvec2 desired=d>1.e-6 ? flat/d : glm::dvec2(0.);
    const glm::dvec2 at(feet.x,feet.z);
    direction={};
    const auto step=std::min(d,double(speed*dt));
    if (step>.0001) {
        crowd::Clearance clear(world,.245f,1.7f,float(feet.y),grounded);
        const double side=turn<0.f ? -1. : 1.;
        for (const double offset:{0.,.66,-.66,1.35,-1.35,1.85,-1.85}) {
            const double arc=offset*side;
            const auto v=desired*std::cos(arc)+glm::dvec2(-desired.y,desired.x)*std::sin(arc);
            const auto end=at+step*v;
            if (clear.obstructed(at,end)) continue;
            float y=float(feet.y);
            clear.settle(end,y,grounded);
            feet={end.x,y,end.y};
            direction=v;
            if (arc!=0.) turn=float(arc);
            break;
        }
    }
    const auto face=engage || direction==glm::dvec2(0.) ? desired : direction;
    const float prior=yaw;
    if (glm::dot(face,face)>.1)
        yaw+=std::clamp(FollowCamera::wrap(float(std::atan2(face.x,-face.y))-yaw),-8.f*dt,8.f*dt);
    nextShot-=dt;
    kick=std::max(0.f,kick-dt*4.f);
    anim::MotionInput motion{};
    motion.speed=speed*float(glm::length(direction));
    motion.turnRate=(yaw-prior)/std::max(dt,.001f);
    motion.arms=aiming ? anim::Arms::Aiming : engage ? anim::Arms::Equipped : anim::Arms::Holstered;
    motion.weaponPitch=float(std::atan2(delta.y-.35,d));
    motion.weaponKick=kick;
    motion.weaponHeavy=weapons::spec(weapon).heavy;
    animator.update(motion,dt);
    world.bodies().SetPosition(body,phys::toJoltPos(feet+centre),JPH::EActivation::DontActivate);
}

glm::dvec3 Patrol::exit(int seat) const {
    const glm::dvec3 side(heading.y,0,-heading.x),along(heading.x,0,heading.y);
    const auto width=kind==Unit::Motorcycle ? .77 : 1.65;
    return at+side*(seat%2 ? -width : width)+along*(seat<2 ? -.38 : -1.6);
}

bool Patrol::boarding(glm::dvec3 player,double now) const {
    if (!car || disabled || inspecting || officers.empty() || car->riderFalls()) return false;
    if (std::any_of(officers.begin(),officers.end(),[](auto& o){return bool(o->doll);})) return false;
    if (!spotted) return now>=leaveAt;
    const auto gap=glm::distance(player,observer());
    return gap>55. && glm::distance(at,observer())<gap*.65;
}

void Patrols::walkOut(Patrol& unit,glm::dvec3 feet) {
    const auto f=unit.heading;
    const int count=unit.kind==Unit::Van ? 4 : 1;
    const int look=unit.uniform();
    for (int i=0;i<count;++i) {
        auto at=unit.car ? unit.exit(i) : feet;
        at.y=p_.world_.groundBelow(at.x,at.z,float(feet.y)+1.2f,float(feet.y)-1.4f);
        if (std::abs(at.y-feet.y)>1.15) continue;
        crowd::Clearance clear(p_.world_,.24f,1.7f,float(at.y),true);
        if (clear.obstructed({at.x,at.z},{at.x,at.z})) continue;
        unit.officers.push_back(std::make_unique<Officer>(p_.world_,p_.people_->rig(look),look,at,
                                 float(std::atan2(f.x,-f.y)),unit.id*8+i));
    }
}

void Patrols::follow(Patrol& unit,std::span<const traffic::Obstacle> traffic,float dt) {
    int index=0;
    const bool boarding=unit.boarding(player_,now());
    bool seated=boarding;
    for (auto& member:unit.officers) {
        Officer& o=*member;
        if (o.doll) continue;
        for (const auto& car:traffic) if (struck(o.feet,car)) {
            o.fall(*p_.people_,glm::vec3(car.vel.x*.7f,2,car.vel.y*.7f));
            if (car.playerDriven) p_.offence(o.feet,0,5000,true);
            break;
        }
        if (o.doll) { seated=false; continue; }
        const bool engage=unit.spotted && !boarding && p_.health_>0.f;
        auto target=engage ? player_ : glm::dvec3(unit.goal.x,o.feet.y,unit.goal.y);
        if (boarding) target=unit.exit(index);
        else if (unit.inspecting) {
            // Search around the smoke without walking into the burning centre.
            const auto angle=now()*.13+double(unit.id%31)+index*1.57;
            target+=glm::dvec3(std::sin(angle),0,std::cos(angle))*8.;
        }
        const auto gap=glm::distance(o.feet,target);
        if (gap>.82) seated=false;
        const glm::vec3 delta=glm::vec3(target-o.feet)+glm::vec3(0,-.25f,0);
        const auto reach=glm::length(delta);
        const auto ray=delta/std::max(reach,.01f);
        o.aiming=engage && gap<38. && reach>.35f;
        const auto gun=o.feet+glm::dvec3(0,1.35,0);
        const auto line=glm::dvec3(ray);
        JPH::BodyID hit;
        glm::dvec3 point;
        const bool blocked=o.aiming && reach>.7f &&
            p_.world_.sweepRound(gun,gun+line*double(reach-.48f),o.body,hit,point) &&
            (!p_.car() || hit!=p_.car()->id());
        const auto offset=glm::dvec3((index%2 ? 1. : -1.)*1.65,0,(index/2 ? 1. : -1.)*1.65);
        ++index;
        const auto speed=boarding ? (gap>.63 ? 3.65f : 0.f) :
                         engage ? (gap>12.+index || (blocked && gap>2.) ? 4.35f : 0.f) : gap>1.5 ? 1.45f : 0.f;
        auto goal=engage && speed>0 && unit.officers.size()>1 ? target+offset : target;
        if (speed>0.f) {
            const glm::dvec2 here(o.feet.x,o.feet.z);
            const auto avoid=[&](const Obstruction& car) {
                const auto next=car.next(here,{goal.x,goal.z});
                goal.x=next.x;
                goal.z=next.y;
            };
            for (const auto& car:traffic) {
                if (car.halfLength<.7f || !traffic::sameLevel(float(o.feet.y),car.y) ||
                    glm::length(car.vel)>1.f || glm::distance(here,glm::dvec2(car.pos))>car.halfLength+3.) continue;
                avoid({car.pos,car.forward,{car.halfWidth+.27,car.halfLength+.27}});
            }
            if (unit.car && glm::distance(unit.at,o.feet)<8.) {
                const auto h=unit.car->spec().half;
                avoid({{unit.at.x,unit.at.z},unit.heading,{h.x+.27,h.z+.27}});
            }
        }
        o.move(goal,speed,engage,dt);
        if (!o.aiming || blocked || o.nextShot>0.f ||
            std::abs(FollowCamera::wrap(std::atan2(ray.x,-ray.z)-o.yaw))>.32f) continue;
        const auto muzzle=glm::vec3(o.feet)+glm::vec3(0,1.35f,0)+ray*.48f;
        const bool scram=unit.kind==Unit::Van;
        Rng random(rng::hash(unit.id,++shots_));
        o.nextShot=random.uniform(.8f,1.5f)*(scram ? .55f : 1.f);
        o.kick=weapons::spec(o.weapon).recoil;
        const float spread=scram ? .046f : .054f;
        const auto dir=weapons::spreadRay(ray,spread,random);
        if (p_.hostileShots_.size()<32) p_.hostileShots_.push_back({o.weapon,muzzle,dir});
        p_.hitByShot(muzzle,dir,55.f,scram ? .084f : .135f,o.weapon);
    }
    if (seated) {
        unit.door=std::min(1.f,unit.door+dt*2.7f);
        if (unit.door>=.9f) {
            unit.officers.clear();
            unit.stopped=0.;
        }
    }
    if (!unit.motor() && unit.active()) unit.at=unit.observer();
}

}
