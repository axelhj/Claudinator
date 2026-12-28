#include "battle_contact.hpp"
#include "play.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

namespace battle {

Contact::~Contact() {
    for (auto& [k,b]:bodies_) destroy(b);
}

void Contact::destroy(Body& b) {
    if (b.id.IsInvalid()) return;
    world_.bodies().RemoveBody(b.id);
    world_.bodies().DestroyBody(b.id);
    b.id=JPH::BodyID();
}

void Contact::retire(int seed) {
    // The top two bits distinguish wrecks and parapets from live units.
    const auto belongs=[&](Key k){return int((k>>16)&0x3fff)==seed;};
    std::erase_if(losses_,belongs);
    std::erase_if(health_,[&](const auto& entry){return belongs(entry.first);});
    std::erase_if(rounds_,[&](const Round& r){return belongs(r.shooter);});
    // finish() drops unseen bodies after the other fronts have registered.
}

void Contact::begin() {
    for (auto& [k,b]:bodies_) b.seen=false;
}

Contact::Body& Contact::sync(Key k,Shape shape,glm::dvec3 at,glm::vec3 up,float heading) {
    auto& b=bodies_[k];
    const bool person=shape<=Shape::Seated;
    const float h=shape==Shape::Standing ? .9f : shape==Shape::Crouching ? .66f :
                  shape==Shape::Seated ? .46f : shape==Shape::Bank ? .31f :
                  shape==Shape::Wreck ? .65f : shape==Shape::Gun ? .79f : 1.15f;
    const auto normal=phys::toJolt(up);
    const auto turn=JPH::Quat::sFromTo(JPH::Vec3::sAxisY(),normal) *
                    JPH::Quat::sRotation(JPH::Vec3::sAxisY(),heading);
    const auto centre=at+glm::dvec3(up)*double(h);
    auto& bi=world_.bodies();
    // Keep actual displacement since the previous contact pass. A new
    // body (including a passenger dismounting) has no path to sweep.
    b.movement = !b.id.IsInvalid() && b.shape == shape ? glm::vec3(centre - b.centre) : glm::vec3(0.f);
    if (!b.id.IsInvalid() && b.shape!=shape) destroy(b);
    if (b.id.IsInvalid()) {
        JPH::RefConst<JPH::Shape> collider;
        if (person) collider=new JPH::CapsuleShape(h-.25f,.25f);
        else if (shape==Shape::Truck) {
            // The bed, sides and cab are solid. Leave the back open to
            // rays above the tailgate, where the seated riders are visible.
            JPH::StaticCompoundShapeSettings truck;
            const auto part=[&](float x,float y,float z,float w,float height,float l) {
                truck.AddShape({x,y-h,z},JPH::Quat::sIdentity(),
                               new JPH::BoxShapeSettings({w,height,l},.02f));
            };
            part(0,.71f,0,1.19f,.68f,4.14f);
            part(0,2.2f,2.98f,1.13f,.8f,1.1f);
            part(0,1.62f,-4.08f,1.16f,.31f,.08f);
            for (float x:{-1.13f,1.13f}) part(x,1.99f,-1.15f,.065f,.64f,2.89f);
            part(0,3.13f,-1.15f,1.07f,.09f,2.88f);
            collider=truck.Create().Get();
        } else {
            const bool gun=shape==Shape::Gun;
            collider=shape==Shape::Bank ? new JPH::BoxShape({1.21f,h,.32f}) :
                     new JPH::BoxShape({gun ? 1.1f : 1.68f,h,gun ? 1.58f : 3.42f});
        }
        // Kinematic contacts push dynamic cars and obstruct the player's
        // character controller. Neither can push the formation off its route.
        JPH::BodyCreationSettings settings(collider,phys::toJoltPos(centre),turn,
            JPH::EMotionType::Kinematic,phys::layers::kMoving);
        settings.mUserData=phys::tag::kMilitary|k;
        if (shape==Shape::Standing || shape==Shape::Crouching) settings.mUserData|=phys::tag::kFootTroop;
        b.id=bi.CreateAndAddBody(settings,JPH::EActivation::DontActivate);
    } else {
        bi.SetPositionAndRotationWhenChanged(b.id,phys::toJoltPos(centre),turn,JPH::EActivation::DontActivate);
    }
    b.shape=shape;
    b.seen=true;
    b.centre=centre;
    return b;
}

void Contact::add(Person& p) {
    if (!p.key || p.posture==Posture::Fallen || health(p.key)<=0.f) return;
    auto& b=sync(p.key,p.posture==Posture::Seated ? Shape::Seated :
        p.posture==Posture::Crouching ? Shape::Crouching : Shape::Standing,p.at,p.up,p.heading);
    b.ladder=p.ladder;
    b.rifle=p.posture!=Posture::Seated && p.posture!=Posture::Climbing &&
            (p.kind==Kind::Infantry || p.kind==Kind::Ops || p.kind==Kind::Crew);
    if (b.rifle && b.aimed>0) { p.heading=b.yaw; p.aim=b.pitch; }
}

bool Contact::ladderBusy(std::uint32_t key) const {
    for (const auto& [id,b]:bodies_)
        if (b.seen && b.ladder==key && health(id)>0.f) return true;
    return false;
}

void Contact::add(MilitaryDraw& unit) {
    using M=MilitaryKind;
    if (!unit.key || unit.kind==M::Wing || unit.kind==M::Quad) return;
    auto shape=unit.wreck ? Shape::Wreck : unit.kind==M::Transport ? Shape::Truck :
               unit.kind==M::Tank ? Shape::Tank : unit.kind==M::Earthwork ? Shape::Bank : Shape::Gun;
    auto& b=sync(unit.key,shape,unit.at,unit.up,unit.yaw);
    if (shape==Shape::Tank && b.aimed>0) {
        unit.aim=b.yaw-unit.yaw;
        unit.firing=b.flash;
    }
}

void Contact::pushFences(phys::Fences& fences) const {
    for (const auto& [key, b] : bodies_) {
        if (!b.seen || b.shape == Shape::Seated || b.shape == Shape::Bank || b.shape == Shape::Wreck) continue;
        const auto d = b.movement;
        // Real path steps are below two metres. Skip teleports and
        // changes in ground height without any horizontal travel.
        if (d.x*d.x + d.z*d.z < 1e-10f || glm::dot(d, d) > 64.f) continue;
        fences.pushThrough(b.id, d, b.shape >= Shape::Tank);
    }
}

void Contact::finish(Play& play,float dt) {
    for (auto i=bodies_.begin();i!=bodies_.end();) {
        if (!i->second.seen) {
            destroy(i->second);
            i=bodies_.erase(i);
        } else ++i;
    }
    if (play.deaths()!=deaths_) {
        deaths_=play.deaths();
        enemies_=0;
        rounds_.clear();
    }
    if (dt<=0) return;
    pushFences(play.fences_);
    advance(play,dt);
    if (play.spawned() && !play.spawnPending_ && play.health()>0.f) respond(play,dt);
}

float Contact::health(Key k) const {
    const auto found=health_.find(k);
    return found==health_.end() ? 1.f : found->second;
}

void Contact::damage(Key k,float fraction,bool player) {
    if (fraction<=0 || health(k)<=0) return;
    if (player) enemies_|=1<<sideOf(k);
    auto& hp=health_.try_emplace(k,1.f).first->second;
    hp=std::max(0.f,hp-fraction);
    if (hp<=0) losses_.push_back(k);
}

void Contact::runOver(JPH::BodyID driver) {
    for (const auto& hit:world_.takeTroopHits()) {
        auto it=bodies_.find(hit.key);
        if (it==bodies_.end() || health(hit.key)<=0.f) continue;
        damage(hit.key,1.f,hit.car==driver);
        destroy(it->second);
        bodies_.erase(it);
        auto& bodies=world_.bodies();
        bodies.AddLinearVelocity(hit.car,-.035f*bodies.GetLinearVelocity(hit.car));
    }
}

void Contact::hit(Key k,const weapons::Spec& spec,bool flame) {
    const auto it=bodies_.find(k);
    if (it==bodies_.end()) return;
    const auto shape=it->second.shape;
    if (shape==Shape::Bank || shape==Shape::Wreck) return;
    const float joules=std::max(0,spec.joules);
    if (shape<=Shape::Seated) {
        const float amount=spec.melee() ? .48f*spec.oomph : flame ? .12f : joules/1250.f;
        damage(k,amount);
    } else damage(k,flame ? .012f : joules/(shape==Shape::Tank ? 145000.f : 32000.f));
}

void Contact::demolish(glm::dvec3 at,float radius) {
    for (const auto& [k,b]:bodies_) {
        if (b.shape==Shape::Bank || b.shape==Shape::Wreck) continue;
        if (glm::distance(b.centre,at)<=radius) damage(k,1.f);
    }
}

void Contact::blast(glm::dvec3 at,float radius,float strength) {
    for (auto& [k,b]:bodies_) {
        if (b.shape==Shape::Bank || b.shape==Shape::Wreck) continue;
        const float reach=float(glm::distance(b.centre,at));
        if (reach>=radius) continue;
        JPH::BodyID hit;
        glm::dvec3 point;
        if (reach>.1f && world_.sweepRound(at,b.centre,{},hit,point) && hit!=b.id) {
            const auto tag=world_.userData(hit);
            if ((tag&phys::tag::kKind)!=phys::tag::kMilitary) continue;
            const auto cover=bodies_.find(Key(tag));
            if (cover!=bodies_.end() && cover->second.shape==Shape::Bank) continue;
        }
        const float factor=b.shape<=Shape::Seated ? 3.f : b.shape==Shape::Tank ? .86f : 1.9f;
        damage(k,factor*strength*(1.f-reach/radius));
    }
}

std::vector<Key> Contact::takeLosses(int seed) {
    std::vector<Key> result;
    std::erase_if(losses_,[&](Key k){
        if (int(k>>16)!=seed) return false;
        result.push_back(k);
        return true;
    });
    std::sort(result.begin(),result.end());
    return result;
}

}
