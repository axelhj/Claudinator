#include "crowd/crowd.hpp"
#include "crowd/clearance.hpp"
#include "spawn_view.hpp"
#include "rng.hpp"
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace crowd {

namespace {

constexpr float kTall = 1.7f;                           

glm::mat4 standing(glm::vec2 pos, float y, float yaw) {
    return glm::translate(glm::mat4(1.0f), glm::vec3(pos.x, y, pos.y)) *
           glm::rotate(glm::mat4(1.0f), -yaw, glm::vec3(0, 1, 0));
}

}              

Crowd::~Crowd() {
    for (Person& p : people_) remove(p);
}

void Crowd::remove(Person& p) {
    p.doll.reset();
    JPH::BodyInterface& bi = world_.bodies();
    if (bi.IsAdded(p.body)) bi.RemoveBody(p.body);
    bi.DestroyBody(p.body);
}

int Crowd::ragdolls() const {
    int n = 0;
    for (const Person& p : people_) n += p.doll != nullptr;
    return n;
}

void Crowd::separate(glm::vec3 player, glm::vec3 playerVel) {
    const glm::vec2 me(player.x, player.z), vel(playerVel.x, playerVel.z);
    for (std::size_t i = 0; i < people_.size(); ++i) {
        Walker& a = people_[i].walker;
        if (a.down()) continue;
        for (std::size_t k = i + 1; k < people_.size(); ++k) {
            Walker& b = people_[k].walker;
            const auto d=glm::vec2(a.precisePosition()-b.precisePosition());
            const float len = glm::length(d);
            if (b.down() || len > 2.0f * kRadius + 0.1f || len < 1e-4f) continue;
            const glm::vec2 push = d / len * (2.0f * kRadius + 0.1f - len) * 0.5f;
            a.shove(push);
            b.shove(-push);
        }
                                                           
        const glm::vec2 d = a.pos() - me;
        const float len = glm::length(d);
        if (len > 0.85f || len < 1e-4f) continue;
        if (glm::length(vel) > kKnockSpeed && glm::dot(vel, d) > 0.0f && len < 0.7f) a.knock(vel * 0.7f);
        else a.shove(d / len * (0.85f - len) * 0.5f);
    }
}

void Crowd::update(glm::vec3 player, glm::vec3 playerVel, glm::vec2 aim, const std::function<bool(glm::dvec2)>& loaded,
                   const std::vector<traffic::Obstacle>& cars, float dt, bool deferSpawn, traffic::Traffic* chase, const CarTarget* target) {
    carInteraction_.reset();
    if (!walks_) return;
    if (!target || glm::length(target->velocity) > 1 ||
        std::none_of(people_.begin(), people_.end(), [&](const Person& p) {
            return assaultOwner_ && p.id == *assaultOwner_ && !p.doll && !p.walker.down();
        })) assaultOwner_.reset();
    const glm::vec2 me(player.x, player.z);
    std::erase_if(people_, [&](Person& p) {
        const bool gone = glm::distance(p.walker.pos(), me) > kDespawn || !loaded(p.walker.precisePosition());
        if (gone) remove(p);
        return gone;
    });
    separate(player, playerVel);

    Threats t;
    t.cars = &cars;
    t.player = me;
    t.aim = aim;
    for (const Person& p : people_)
        if (p.walker.knockedThisFrame()) t.alarm = p.walker.pos();
    JPH::BodyInterface& bi = world_.bodies();
    for (Person& p : people_) {
        if (p.burning > 0.0f) {
            p.burnDamage += 0.40f * std::min(p.burning, dt);
            p.burning = std::max(0.0f, p.burning - dt);
            if (p.burnDamage >= 1.0f && !p.incapacitated) {
                p.incapacitated = true;
                if (!p.doll) {
                    p.walker.knock(p.walker.velocity() * 0.45f);
                    fall(p);
                }
            }
        }
        if (p.doll) {                                                 
            const glm::vec3 h = p.doll->hips();
            p.walker.lie({h.x, h.z});
            p.lying += dt;
            if (!p.incapacitated && ((p.lying > 3.0f && p.doll->resting()) || p.lying > 9.0f)) rise(p);
            continue;
        }
        const float y = p.y;
        t.y = y;
        Clearance path(world_, kRadius, kTall, y, p.grounded);
        t.obstructed = [&](glm::dvec2 from, glm::dvec2 to) { return path.obstructed(from, to); };
        const auto* car=p.walker.impact(t);
        if (p.walker.state() == WalkerState::Down) {
            if (p.walker.knockedThisFrame() && glm::length(p.blow) == 0) {
                const auto velocity = p.walker.velocity();
                const float speed = glm::length(velocity);
                const glm::vec3 dir = speed > .001f ? glm::vec3(velocity.x / speed, 0, velocity.y / speed) : glm::vec3(0);
                p.blow = dir * std::min(120.0f, 12.0f * speed);
                p.blowAt = glm::vec3(p.walker.pos().x, p.y + .9f, p.walker.pos().y) - dir * .2f;
            }
            p.carResponse.cancel();
            fall(p,car && car->playerDriven);
            continue;
        }
        updateHostility(p, t, player, dt, chase, target);
        if (p.tookCar) continue;
        p.walker.update(t, dt);
        p.walker.keepOutOfCars(t);
        if (p.walker.state() == WalkerState::Down) {                                         
            fall(p);
            continue;
        }
        const auto q=p.walker.precisePosition();
        path.settle(q, p.y, p.grounded);
        auto motion = p.walker.motion();
        if (p.carResponse.sequence()) {
            const auto pose = p.carResponse.sequence()->player();
            motion.act = pose.act; motion.phase = pose.phase;
        } else if (p.punch > 0) {
            motion.act = anim::Act::Reach;
            motion.phase = std::sin(std::min(p.punch / .3f, 1.0f) * 3.14159265f);
        }
        if (p.hostility > 0.0f && !p.carResponse.arrived()) {
            motion.arms = t.pursuitStop > 1.0f ? anim::Arms::Aiming : anim::Arms::Equipped;
            motion.weaponHeavy = weapons::spec(p.weapon).heavy;
            motion.weaponKick = p.recoil;
        }
        p.animator.update(motion, dt);
        bi.SetPosition(p.body, JPH::RVec3(q.x, p.y, q.y), JPH::EActivation::DontActivate);
    }
    std::erase_if(people_, [&](Person& p) {
        if (p.tookCar) remove(p);
        return p.tookCar;
    });
    if (!deferSpawn) populate(player, loaded, nullptr, 1);
}

                                                                                       
void Crowd::fall(Person& p,bool player) {
    reportInjury(p,player);
    const anim::Rig& rig = variants_.rig(p.variant);
    std::vector<glm::mat4> nodes = anim::globals(rig, p.animator.pose());
    const glm::mat4 at = standing(p.walker.pos(), p.y, p.walker.yaw());
    for (glm::mat4& m : nodes) m = at * m;
    const glm::vec2 v = p.walker.velocity();
    const glm::vec3 vel(v.x, std::min(.5f, .02f * glm::length(v)), v.y);
    world_.bodies().RemoveBody(p.body);
    p.doll = std::make_unique<phys::Ragdoll>(world_, rig, variants_.look(p.variant).build, nodes, vel,
                                             phys::tag::kLimb | (p.id << 8));
    p.lying = 0.0f;
    if (glm::length(p.blow) > 0.0f) {                                          
        p.doll->push(p.doll->nearest(p.blowAt), p.blow);
        p.blow = glm::vec3(0.0f);
    }
}

                                                                     
void Crowd::rise(Person& p) {
    const glm::vec3 h = p.doll->hips();
    const float ground = world_.groundBelow(h.x, h.z, h.y + 1.0f, h.y - 3.0f);
    glm::vec3 feet;
    float yaw = 0.0f;
    p.animator.takeOver(p.doll->standFrame(ground, feet, yaw));
    p.walker.standUp({feet.x, feet.z}, yaw, !p.doll->faceUp());
    p.y = ground;
    p.doll.reset();
    JPH::BodyInterface& bi = world_.bodies();
    bi.SetPosition(p.body, JPH::RVec3(feet.x, feet.y, feet.z), JPH::EActivation::DontActivate);
    bi.AddBody(p.body, JPH::EActivation::DontActivate);
}

void Crowd::ignite(JPH::BodyID id, glm::vec3 source,bool player) {
    for (Person& p : people_)
        if (p.body == id || (p.doll && p.doll->part(id) >= 0)) {
            if (!p.burning && !p.incapacitated) reportInjury(p,player);
            p.burning = 4.0f;
            p.burnDamage += 0.085f;
            p.hostility = 0.0f;
            p.walker.fleeFrom({source.x, source.z});
            return;
        }
}

void Crowd::blast(glm::vec3 at, float radius,bool player) {
    for (Person& p : people_) {
        const glm::vec3 d = glm::vec3(p.walker.pos().x, p.y + .8f, p.walker.pos().y) - at;
        if (glm::length(d) < radius) hit(p.body, at + d, 20.0f * d / radius + glm::vec3(0, 18, 0),false,player);
    }
}

void Crowd::fires(std::vector<fx::Source>& out) const {
    for (const Person& p : people_)
        if (p.burning > 0.0f)
            out.push_back({p.doll ? glm::dvec3(p.doll->hips()) : glm::dvec3(p.walker.precisePosition().x,p.y+.7f,p.walker.precisePosition().y),
                           {}, .35f, .9f});
}

bool Crowd::hit(JPH::BodyID id, glm::vec3 point, glm::vec3 impulse, bool bullet,bool player) {
    for (Person& p : people_) {
        if (p.doll) {
            const int part = p.doll->part(id);
            if (part < 0) continue;
            p.incapacitated |= bullet;
            p.doll->push(part, impulse);
            p.lying = std::min(p.lying, 1.0f);
            return true;
        }
        if (p.body != id) continue;
        p.incapacitated |= bullet;
        if (p.weapon != weapons::Id::Count) p.hostility = 8.0f;
        p.walker.knock(glm::vec2(impulse.x, impulse.z) * 0.02f);
        p.blow = impulse, p.blowAt = point;
        p.carResponse.cancel();
        fall(p,player);
        return true;
    }
    return false;
}

void Crowd::populate(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                     const SpawnView* view, int budget) {
    if (!walks_ || int(people_.size()) >= kWalkers) return;
    int want = kWalkers;
    if (busy_) {                                                 
        float b = 0.0f;
        for (const glm::vec2 d : {glm::vec2(0.0f), glm::vec2(60.0f, 0.0f), glm::vec2(-60.0f, 0.0f), glm::vec2(0.0f, 60.0f), glm::vec2(0.0f, -60.0f)})
            b += busy_(glm::dvec2(player.x + d.x, player.z + d.y)) * 0.2f;
        want = target(b);
    }
    for(int id:walks_->promenades)
        if(glm::distance(walks_->lanes[id].pts.front(),glm::dvec2(player.x,player.z))<105.) {
            want=kWalkers;
            break;
        }
    for (int id:walks_->waterfront) {
        const auto p=walks_->lanes[id].pts.front();
        if (glm::distance(p,glm::dvec2(player.x,player.z))>110.) continue;
        const auto* lake=walks_->plan->island().ponds().at(p,3.);
        want=std::max(want,lake && lake->urban ? 18 : 6);
        break;
    }
    for (int i = 0; i < budget && int(people_.size()) < want; ++i) spawn(player, loaded, view);
}

void Crowd::spawn(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded, const SpawnView* view) {
    Rng r(rng::hash(seed_, 0x9ED, std::int64_t(spawned_++)));
    const grid::CellCoord centre = grid::cellAt(player.x, player.z);
    int shop=-1;
    double near=114.;
    const glm::dvec2 here(player.x,player.z);
    for (const int id:walks_->waterfront) {
        const auto& lane=walks_->lanes[id];
        const double d=glm::distance(lane.point(lane.length()*.5),here)+r.uniform(0,83);
        if (d<near && lane.length()>=4.) near=d,shop=id;
    }
    for(const int id:walks_->promenades) {
        const auto& lane=walks_->lanes[id];
        const double d=glm::distance(lane.point(lane.length()*.45),here)+r.uniform(0,30);
        if(d<near) near=d,shop=id;
    }
    for (int tries = 0; tries < 6; ++tries) {
        // Bias early attempts toward cells in the reachable disc.
        const auto cell=tries<4 ? grid::cellAt(here.x+r.uniform(-kSpawnFar,kSpawnFar),here.y+r.uniform(-kSpawnFar,kSpawnFar)) :
            grid::CellCoord{centre.x+r.range(-1,1),centre.z+r.range(-1,1)};
        const auto it = walks_->byCell.find(grid::key(cell));
        const bool strolling=shop>=0 && tries<3 && r.chance(.77f);
        if (!strolling && (it == walks_->byCell.end() || it->second.empty())) continue;
        const int lane = strolling ? shop : it->second[r.below(std::uint32_t(it->second.size()))];
        const traffic::Lane& l = walks_->lanes[std::size_t(lane)];
        if (l.length() < 4.0) continue;
        const double s = double(r.uniform(1.0f, float(l.length()) - 1.0f));
        // The walker is offset from the lane centre. Test the actual spawn
        // footprint so a bollard on that side cannot trap the new pedestrian.
        const glm::dvec2 p(Walker(*walks_, lane, s, rng::hash(seed_, 0x3A1C, std::int64_t(spawned_))).precisePosition());
        const float dist = glm::distance(glm::vec2(p), glm::vec2(player.x, player.z));
        const float minimum = view && view->unrestricted() ? 6.0f : kSpawnNear;
        if (dist < minimum || dist > kSpawnFar || !loaded(p)) continue;
        if (!strolling && busy_ && r.uniform() > busy_(p)) continue;
        bool clear = true;
        for (const Person& o : people_) clear = clear && glm::distance(o.walker.precisePosition(),p) > (strolling?1.95f:3.f);
        if (!clear) continue;
        const auto h = walks_->height(lane, p);                                     
        const float expected = h ? float(*h) : player.y;
        const float y = world_.groundBelow(p.x, p.y, expected + 1.f, expected - 3.f);
        if (y < expected - 2.95f || y > expected + .48f) continue;
        Clearance spawn(world_, kRadius, kTall, y, true);
        if (spawn.obstructed(p,p)) continue;
        if (view && !view->unrestricted() && !view->hidden({float(p.x), y, float(p.y)}, 1.5f)) continue;
        add(lane, s, p, y, 1 + int(r.below(std::uint32_t(People::kVariants - 1))));
        people_.back().grounded = true;
        return;
    }
}

void Crowd::throwRider(int variant,const glm::mat4& bike,std::vector<glm::mat4> nodes,glm::vec3 velocity) {
    for (auto& m:nodes) m=bike*m;
    const auto at=glm::vec3(nodes[anim::bone::Hips][3]);
    const auto push=-glm::vec3(bike[0]);
    const float yaw=std::atan2(push.x,-push.z);
    if (walks_ && !walks_->lanes.empty()) stepOut(at,yaw,variant);
    else {
        auto path=std::make_shared<traffic::Lanes>();
        const glm::dvec2 foot(at.x,at.z),d(bike[2].x,bike[2].z);
        auto& lane=path->lanes.emplace_back();
        lane.pts={foot-15.*d,foot+15.*d};
        lane.at={0.,30.};
        ++spawned_;
        add(0,15.,foot,at.y,variant,path);
        people_.back().walker.stepOut(foot,yaw);
    }
    auto& p=people_.back();
    const auto v=velocity+push*2.7f+glm::vec3(0,.55f,0);
    p.walker.knock({v.x,v.z});
    world_.bodies().RemoveBody(p.body);
    p.doll=std::make_unique<phys::Ragdoll>(world_,variants_.rig(variant),variants_.look(variant).build,
                                         nodes,v,phys::tag::kLimb | (p.id<<8));
    p.doll->tumble(glm::vec3(bike[2])*2.f);
}

void Crowd::stepOut(glm::vec3 feet, float yaw, int variant) {
    if (!walks_ || walks_->lanes.empty()) return;
    double s = 0.0;
    const int lane = std::max(walks_->nearest({feet.x, feet.z}, glm::dvec2(0.0), 60.0, s), 0);
    ++spawned_;
    add(lane, s, {feet.x, feet.z}, feet.y,
        variant >= 0 ? variant : 1 + int(rng::hash(seed_, 0xD0A, std::int64_t(spawned_)) % (People::kVariants - 1)));
    people_.back().walker.stepOut({feet.x, feet.z}, yaw);
}

void Crowd::add(int lane,double s,glm::dvec2 p,float y,int variant,std::shared_ptr<const traffic::Lanes> paths) {
    if (!paths) paths=walks_;
    JPH::BodyCreationSettings body(
        JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0.0f, 0.5f * kTall, 0.0f), JPH::Quat::sIdentity(),
                                            new JPH::CapsuleShape(0.5f * kTall - kRadius, kRadius))
            .Create()
            .Get(),
        JPH::RVec3(p.x, y, p.y), JPH::Quat::sIdentity(), JPH::EMotionType::Kinematic,
        phys::layers::kPeople);
    body.mUserData = phys::tag::kPerson | spawned_;
    const JPH::BodyID id = world_.bodies().CreateAndAddBody(body, JPH::EActivation::DontActivate);
    people_.push_back({paths, Walker(*paths, lane, s, rng::hash(seed_, 0x3A1C, std::int64_t(spawned_))),
                       anim::Animator(variants_.rig(variant)), y, variant, spawned_, id, nullptr});
    const auto armed = rng::hash(seed_, spawned_, 0xA60) % 100;
    if (armed < 24)
        people_.back().weapon = armed < 5 ? weapons::Id::Compact : armed < 10 ? weapons::Id::HeavyPistol : weapons::Id::Pistol;
}

void Crowd::obstacles(std::vector<traffic::Obstacle>& out) const {
    for (const Person& p : people_) {
        const float y = p.walker.yaw();
        out.push_back({p.walker.pos(), {std::sin(y), -std::cos(y)}, p.walker.velocity(), 0.4f, 0.4f, p.y});
    }
}

void Crowd::draws(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints) const {
    std::vector<glm::mat4> one, nodes;
    for (const Person& p : people_) {
        one.clear();
        if (p.doll) {                                         
            const anim::Rig& rig = variants_.rig(p.variant);
            p.doll->nodes(nodes);
            const glm::vec3 o = p.doll->hips();
            const glm::mat4 back = glm::translate(glm::mat4(1.0f), -o);
            for (const anim::Joint& j : rig.joints) one.push_back(back * nodes[std::size_t(j.node)] * j.inverseBind);
            one.push_back(glm::mat4(0.0f));
            feet.push_back(glm::dvec3(o));
        } else {
            p.animator.skin(p.walker.yaw(), one);
            one.back() = glm::mat4(0.0f);            
            feet.push_back({p.walker.precisePosition().x,p.y,p.walker.precisePosition().y});
        }
        joints.insert(joints.end(), one.begin(), one.end());
        variants.push_back(p.variant);
    }
}

}                    
