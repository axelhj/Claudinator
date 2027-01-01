#include "residents.hpp"
#include "fire.hpp"

#include "anim/indoor_pose.hpp"
#include "gen/shop_attendant.hpp"
#include "rng.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <numbers>

namespace {
constexpr float kRadius=.231f;

float centre(const anim::Build& build,float seat) {
    return seat>0 ? seat+.26f*build.height : build.height*.5f;
}

float turn(float yaw,float target,float dt) {
    const auto angle=std::remainder(target-yaw,2.f*std::numbers::pi_v<float>);
    return yaw+std::clamp(angle,-4.15f*dt,4.15f*dt);
}
}

Residents::~Residents() { clear(); }

glm::dvec3 Residents::position(glm::vec2 local) const {
    const auto d=front_*local.y+glm::vec2(front_.y,-front_.x)*local.x;
    return floor_+glm::dvec3(d.x,0,d.y);
}

float Residents::heading(glm::vec2 dir) const {
    const auto d=front_*dir.y+glm::vec2(front_.y,-front_.x)*dir.x;
    return std::atan2(d.x,-d.y);
}

void Residents::remove(Person& p) {
    if (p.body.IsInvalid()) return;
    world_.remove({p.body});
    p.body=JPH::BodyID();
}

void Residents::add(Person& p) {
    if (p.sleeping || !active_ || !p.body.IsInvalid()) return;
    const auto& build=people_->look(p.variant).build;
    const float h=centre(build,p.plan.seat);
    const auto at=p.feet+glm::dvec3(0,h,0);
    JPH::BodyCreationSettings body(new JPH::CapsuleShape(h-p.plan.seat-kRadius,kRadius),
                                   phys::toJoltPos(at),JPH::Quat::sIdentity(),
                                   JPH::EMotionType::Kinematic,phys::layers::kPeople);
    body.mUserData=phys::tag::kPerson | phys::tag::kResident | std::uint32_t(p.plan.id);
    p.body=world_.bodies().CreateAndAddBody(body,JPH::EActivation::DontActivate);
}

void Residents::clear() {
    for (auto& p:people) remove(p);
    people.clear();
    level_=-1;
    active_=false;
}

void Residents::show(const gen::InteriorPlan& plan,int level,bool active) {
    if (!people_) return;
    if (level<0 || level>=int(plan.floors.size())) return clear();
    const float elevation=level ? plan.floors[level].base : plan.door.y;
    const auto floor=plan.world({0,elevation,0});
    if (prepare(plan.seed,level,floor,plan.front,active,plan.breaches.size()))
        populate(gen::occupants(plan,level));
}

void Residents::show(const gen::Counter& counter) {
    if (!people_ || !prepare(counter.seed,0,counter.centre,counter.facing,true,0)) return;
    const auto span=counter.halfWalk;
    populate({{counter.seed,false,0,{0,1},{{-span,0},{span,0}},true}});
}

bool Residents::prepare(std::uint64_t seed,int level,glm::dvec3 floor,glm::vec2 front,bool active,std::size_t breaches) {
    if (seed_==seed && level_==level && floor_==floor && breaches_==breaches) {
        // Preserve the same gait and position across the entrance threshold.
        if (active_==active) return false;
        active_=active;
        for (auto& p:people) active ? add(p) : remove(p);
        return false;
    }
    clear();
    active_=active;
    level_=level;
    seed_=seed;
    breaches_=breaches;
    floor_=floor;
    front_=front;
    return true;
}

void Residents::populate(std::vector<gen::Occupant> actors) {
    std::erase_if(asleep,[&](const auto& pair){ return pair.second.until<=time_; });
    people.reserve(actors.size());
    for (auto& a:actors) {
        Rng random(a.id);
        const auto variant=a.officer ? People::kOfficer+random.range(0,1) : random.range(1,People::kVariants-1);
        auto& p=people.emplace_back(Person{std::move(a),variant,anim::Animator(people_->rig(variant))});
        p.at=p.plan.route.front();
        p.yaw=heading(p.plan.facing);
        p.gait=random.uniform(.694f,1.235f);
        p.time=random.uniform(0.f,30.f);
        if (const auto i=asleep.find(p.witness());i!=asleep.end()) {
            p.at=i->second.at;
            p.yaw=i->second.yaw;
            p.sleeping=true;
            p.slump=1.f;
            p.animator.update({.act=anim::Act::Down},.01f);
            p.animator.update({.act=anim::Act::Down},2.f);
        }
        p.feet=position(p.at);
        add(p);
    }
}

void Residents::move(Person& p,float dt,glm::dvec3 player) {
    const auto& route=p.plan.route;
    p.pause=std::max(0.f,p.pause-dt);
    const auto to=glm::vec2(player.x-p.feet.x,player.z-p.feet.z);
    const bool near=active_ && std::abs(player.y-p.feet.y)<1.17 && glm::dot(to,to)<1.07f;
    if (near && !p.yielding) {
        const auto delta=position(route[p.next])-p.feet;
        if (to.x*delta.x+to.y*delta.z>0) {
            p.next-=p.direction;
            p.direction=-p.direction;
            p.pause=.115f;
        }
    }
    p.yielding=near;
    const auto delta=route[p.next]-p.at;
    const float distance=glm::length(delta);
    const bool serving=p.plan.clerk && glm::dot(to,front_)>0 && glm::dot(to,to)<14.f &&
                       std::abs(player.y-p.feet.y)<1.17;
    float desired=distance>.001f ? heading(delta) : p.yaw;
    if (serving) desired=std::atan2(to.x,-to.y);
    else if (p.plan.clerk && p.pause>0) desired=heading({0,1});
    const float oldYaw=p.yaw;
    p.yaw=turn(p.yaw,desired,dt);
    const auto facing=std::cos(p.yaw-desired);
    const auto motion=position(route[p.next])-p.feet;
    const bool waiting=near && to.x*motion.x+to.y*motion.z>0;
    const float speed=serving || waiting || p.pause>0 ? 0.f : p.gait*glm::smoothstep(.15f,.93f,facing);
    p.speed+=std::clamp(speed-p.speed,-6.f*dt,3.f*dt);
    const float step=std::min(p.speed*dt,distance);
    if (distance>.0001f) p.at+=delta*(step/distance);
    if (distance<=step+.0001f) {
        p.at=route[p.next];
        if (p.next==0 || p.next==int(route.size())-1) {
            p.pause=1.045f+.873f*(1.f+std::sin(p.time*.432f));
            p.direction=-p.direction;
            p.speed=0;
        }
        p.next+=p.direction;
    }
    p.animator.update({.speed=p.speed,.turnRate=(p.yaw-oldYaw)/dt},dt);
    p.feet=position(p.at);
    if (!p.body.IsInvalid()) {
        const auto centre=p.feet+glm::dvec3(0,people_->look(p.variant).build.height*.5f,0);
        world_.bodies().SetPosition(p.body,phys::toJoltPos(centre),JPH::EActivation::DontActivate);
    }
}

void Residents::update(float dt,glm::dvec3 player) {
    time_+=dt;
    if (dt<=0) return;
    dt=std::min(dt,.1f);
    for (auto& p:people) {
        p.time+=dt;
        if (p.sleeping) {
            if (p.plan.clerk && p.slump<1.f)
                p.yaw=turn(p.yaw,heading({std::copysign(1.f,p.at.x),0}),dt*2.f);
            p.slump=std::min(1.f,p.slump+dt*1.564f);
            if (!p.plan.seated()) p.animator.update({.act=anim::Act::Down},dt);
        } else if (!p.plan.seated()) move(p,dt,player);
    }
}

void Residents::draws(std::vector<int>& variants,std::vector<glm::dvec3>& feet,std::vector<glm::mat4>& joints) const {
    std::vector<glm::mat4> one;
    for (const auto& p:people) {
        one.clear();
        if (p.plan.seated()) {
            const auto& rig=people_->rig(p.variant);
            const auto& build=people_->look(p.variant).build;
            const auto pose=anim::chairPose(rig,build,p.plan.seat,p.time,glm::smoothstep(0.f,1.f,p.slump));
            const auto model=glm::rotate(glm::mat4(1),-p.yaw,glm::vec3(0,1,0));
            anim::skinMatrices(rig,anim::globals(rig,pose),model,one);
            one.push_back(glm::mat4(0.f));
        } else {
            p.animator.skin(p.yaw,one);
            one.back()=glm::mat4(0.f);
        }
        feet.push_back(p.feet);
        variants.push_back(p.variant);
        joints.insert(joints.end(),one.begin(),one.end());
    }
}

std::uint64_t Residents::witness(glm::dvec3 at,double range) const {
    std::uint64_t id=0;
    for (const auto& p:people) {
        if (p.sleeping) continue;
        const double d=glm::distance(at,p.feet+glm::dvec3(0,p.plan.seated() ? 1.21 : 1.61,0));
        if (d>=range) continue;
        range=d;
        id=p.witness();
    }
    return id;
}

Residents::Injury Residents::sleep(Person& p,bool flame) {
    remove(p);
    p.sleeping=true;
    // The fall runs backwards. Face away from the middle of the
    // counter so the resting pose fits along the narrow staff aisle.
    const auto yaw=p.plan.clerk ? heading({std::copysign(1.f,p.at.x),0}) : p.yaw;
    asleep[p.witness()]={p.at,yaw,time_+1200.,flame ? time_+9. : 0.};
    return {p.witness(),p.feet,p.plan.officer};
}

std::optional<Residents::Injury> Residents::hit(JPH::BodyID body,bool flame) {
    if (!body.IsInvalid()) for (auto& p:people) if (body==p.body) return sleep(p,flame);
    return std::nullopt;
}

std::vector<Residents::Injury> Residents::expose(const fire::Scene& scene) {
    std::vector<Injury> victims;
    if (people.empty()) return victims;
    for (const auto& b:scene.active()) {
        if (b.view.seed!=seed_ || !b.view.burning() || scene.seconds()<b.start) continue;
        const float reach=.85f+.32f*float(scene.seconds()-b.start);
        for (auto& p:people) {
            const auto d=glm::vec3(p.feet-b.origin);
            const glm::vec3 local(b.front.y*d.x-b.front.x*d.z,d.y+.58f,b.front.x*d.x+b.front.y*d.z);
            if (!b.view.covers(local) || glm::distance(glm::vec2(local.x,local.z),
                glm::vec2(b.view.hit.x,b.view.hit.z))>reach) continue;
            if (!p.sleeping) victims.push_back(sleep(p,true));
            else if (auto& end=asleep.at(p.witness()).flames;end==0.) end=time_+9.;
        }
    }
    return victims;
}

void Residents::fires(std::vector<fx::Source>& out) const {
    for (const auto& p:people) if (p.sleeping) {
        const double left=asleep.at(p.witness()).flames-time_;
        if (left<=0.) continue;
        const float power=float(std::min(1.,left*.5));
        const auto at=p.feet+glm::dvec3(0.,p.plan.seat+.29+.62*(1.-p.slump),0.);
        out.push_back({at,{},.46f*power,.83f*power,floor_.y+2.55});
    }
}

std::vector<Residents::Injury> Residents::blast(glm::dvec3 at,float radius) {
    std::vector<Injury> victims;
    for (auto& p:people) {
        if (p.sleeping) continue;
        if (glm::distance(at,p.feet+glm::dvec3(0,.82,0))<radius) victims.push_back(sleep(p));
    }
    return victims;
}
