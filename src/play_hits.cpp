                                                                          
#include "play.hpp"
#include "swimming.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

void Play::pushBushes(const std::vector<traffic::Obstacle>& moving, const phys::Vehicle* car, float dt) {
    std::vector<traffic::Obstacle> pushers = moving;
    if (!car && player_) {
        const glm::vec3 f = player_->feet(), v = player_->velocity();
        pushers.push_back({{f.x, f.z}, {0.0f, 1.0f}, {v.x, v.z}, 0.3f, 0.3f, f.y});
    }
    const std::vector<float> slow = bushes_.update(pushers, dt);
    if (!car) return;
    const glm::vec3 p = car->position(), v = car->velocity();
    for (std::size_t i = 0; i < moving.size(); ++i)
        if (slow[i] > 0.0f && glm::distance(moving[i].pos, glm::vec2(p.x, p.z)) < 0.01f && glm::length(v) > 1e-3f) {
            const glm::vec3 dv = -glm::normalize(v) * std::min(slow[i], glm::length(v));
            world_.bodies().AddLinearVelocity(car->id(), phys::toJolt(dv));
        }
}

void Play::hitByCar(const std::vector<traffic::Obstacle>& moving) {
    if (!player_ || !people_) return;
    const glm::vec3 feet = player_->feet();
    const glm::vec2 me(feet.x, feet.z);
    for (const traffic::Obstacle& c : moving) {
        if (!traffic::sameLevel(feet.y,c.y) || glm::length(c.vel) < kKnockSpeed) continue;
        const glm::vec2 d = me - c.pos, r(-c.forward.y, c.forward.x);
        if (std::abs(glm::dot(d, c.forward)) > c.halfLength + 0.35f || std::abs(glm::dot(d, r)) > c.halfWidth + 0.35f)
            continue;
        hurtPlayer(std::clamp((glm::length(c.vel) - kKnockSpeed) * .041f, .05f, 1.0f));
        const glm::vec2 side = r * (glm::dot(d, r) > 0.0f ? 2.0f : -2.0f);
        knockPlayer(glm::vec3(c.vel.x * 0.9f + side.x, 2.0f + 0.1f * glm::length(c.vel), c.vel.y * 0.9f + side.y));
        return;
    }
}

void Play::knockPlayer(glm::vec3 vel) {
    if (!player_ || !animator_ || !people_ || doll_ || cars_.driving() || flying() || boating()) return;
    descent_={};
    const anim::Rig& rig = people_->rig(0);
    std::vector<glm::mat4> nodes = anim::globals(rig, animator_->pose());
    const glm::mat4 at = glm::rotate(glm::mat4(1.0f), -player_->yaw(), glm::vec3(0, 1, 0));
    for (glm::mat4& m : nodes) m = at * m;
    doll_ = std::make_unique<phys::Ragdoll>(world_, rig, people_->look(0).build, nodes, vel, phys::tag::kLimb, player_->position());
    dollTime_ = fallPeak_ = 0.0f;
    aiming_ = false;
}

void Play::explosions() {
    while (const auto crash=planes_.takeParkedCrash()) rocketBurst(glm::vec3(crash->at),{},crash->player);
    for (const Cars::Blast& b : cars_.takeBlasts()) {
        if (!b.reported) {
            igniteNear(b.at,3.f,true,false,b.driven);
            particles_.burst(glm::dvec3(b.at));
            reportBlast(b.at,false);
        }
        if (!player_) continue;
        if (b.driven) {
            clearBoarding();
            player_->teleport(b.out);
            ++blownUp_;
        }
        const glm::vec3 away = player_->feet() - b.at;
        const float d = glm::length(away);
        if (b.driven) hurtPlayer(1.f);
        if (d > kBlastReach) continue;
        if (!b.driven) hurtPlayer(.85f * (1.f - d / kBlastReach));
        const glm::vec2 flat(away.x,away.z);
        const glm::vec2 dir = glm::length(flat) > 0.01f ? glm::normalize(flat) : glm::vec2(1.0f, 0.0f);
        const float push = 4.0f + 8.0f * (1.0f - d / kBlastReach);
        knockPlayer(glm::vec3(dir.x * push, 3.0f + 0.5f * push, dir.y * push));
    }
}

                                                                      
void Play::updateDoll(float dt) {
    if (driving() && !down() && cars_.driven()->riderFalls() && player_ && people_ && animator_) {
        const auto& bike=*cars_.driven();
        // Start from the rolled saddle and inherit its point velocity.
        // Using the standing pose here would pop the rider upright again.
        const auto origin=bike.precisePosition();
        const auto basis=glm::mat3(bike.visualBody(1.f,origin));
        const auto seat=origin+glm::dvec3(basis*gen::carCabin(bike.spec().model).seat);
        const auto omega=phys::toGlm(world_.bodies().GetAngularVelocity(bike.id()));
        const auto velocity=phys::toGlm(world_.bodies().GetPointVelocity(bike.id(),phys::toJoltPos(seat)));
        auto nodes=sitting(0).nodes;
        const auto rotation=glm::rotate(glm::mat4(basis),glm::pi<float>(),glm::vec3(0,1,0));
        for (auto& node:nodes) node=rotation*node;
        cars_.leave();
        clearBoarding();
        player_->teleport(seat,velocity);
        doll_=std::make_unique<phys::Ragdoll>(world_,people_->rig(0),people_->look(0).build,nodes,
                                             velocity,phys::tag::kLimb,seat);
        doll_->tumble(omega);
        dollTime_=fallPeak_=0.f;
        aiming_=false;
    }
    if (!doll_ || health_ <= 0.0f) return;
    const auto hips = doll_->preciseHips();
    player_->teleport(hips);
    const auto surface=phys::swimSurface(plan_.island(),{hips.x,hips.z},waterTime_.value_or(float(time_)));
    if (surface && hips.y<=*surface) {
        const float impact=std::max(fallPeak_,doll_->fallSpeed());
        doll_.reset();
        fallPeak_=dollTime_=0.f;
        player_->teleport({hips.x,*surface-phys::Player::kSwimDepth,hips.z});
        phys::stepSwimmer(*player_,{},phys::World::kStep,surface,particles_);
        hurtPlayer(std::max(0.f,impact-14.f)*.05f);
        return;
    }
    dollTime_ += dt;
    if (fallPeak_ > 0) {
        const float speed = doll_->fallSpeed();
        fallPeak_ = std::max(fallPeak_, speed);
        if (speed > fallPeak_ - 3.f) return;
        hurtPlayer((fallPeak_ - 8.5f) * .075f);
        fallPeak_ = 0;
        dollTime_ = 0;
        return;
    }
    if (!((dollTime_ > 2.5f && doll_->resting()) || dollTime_ > 7.0f)) return;
    const glm::dvec3 origin(hips.x, 0., hips.z);
    const float ground = world_.groundBelow(hips.x, hips.z, hips.y + 1.0f, hips.y - 3.0f);
    glm::vec3 feet;
    float yaw = 0.0f;
    animator_->takeOver(doll_->standFrame(ground, feet, yaw, origin));
    upFront_ = !doll_->faceUp();
    getUp_ = upFront_ ? crowd::Walker::kGetUpFrontTime : crowd::Walker::kGetUpTime;
    doll_.reset();
    player_->teleport(origin + glm::dvec3(feet) + glm::dvec3(0., .02, 0.));
    player_->face(yaw);
    lastYaw_ = yaw;
}

bool Play::shootNearest() {
    if (!player_ || !crowd_ || down() || cars_.driving() || boating()) return false;
    const glm::vec3 from = player_->feet() + glm::vec3(0.0f, 1.4f, 0.0f);
    int best = -1;
    float bestD = 60.0f;
    glm::vec3 dir(0.0f);
    for (int i = 0; i < crowd_->count(); ++i) {                             
        if (crowd_->walker(i).down()) continue;
        const glm::vec2 p = crowd_->walker(i).pos();
        const float d = glm::distance(p, glm::vec2(from.x, from.z));
        const glm::vec3 to(p.x, world_.groundBelow(p.x, p.y, from.y + 5.0f, from.y - 10.0f) + 1.2f, p.y);
        JPH::BodyID id;
        glm::vec3 at;
        if (d > bestD || !world_.castRay(from, glm::normalize(to - from), d + 1.0f, id, at) ||
            (world_.userData(id) & phys::tag::kKind) != phys::tag::kPerson)
            continue;
        bestD = d, best = i, dir = glm::normalize(to - from);
    }
    return best >= 0 && fire(from, dir);
}
