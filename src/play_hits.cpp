// Play's hits: the player knocked over by cars, and shots (see play.hpp).
#include "play.hpp"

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
        if (glm::length(c.vel) < kKnockSpeed) continue;
        const glm::vec2 d = me - c.pos, r(-c.forward.y, c.forward.x);
        if (std::abs(glm::dot(d, c.forward)) > c.halfLength + 0.35f || std::abs(glm::dot(d, r)) > c.halfWidth + 0.35f)
            continue;
        const glm::vec2 side = r * (glm::dot(d, r) > 0.0f ? 2.0f : -2.0f);
        knockPlayer(glm::vec3(c.vel.x * 0.9f + side.x, 2.0f + 0.1f * glm::length(c.vel), c.vel.y * 0.9f + side.y));
        return;
    }
}

void Play::knockPlayer(glm::vec3 vel) {
    if (!player_ || !animator_ || !people_ || doll_ || cars_.driving() || boating()) return;
    const anim::Rig& rig = people_->rig(0);
    std::vector<glm::mat4> nodes = anim::globals(rig, animator_->pose());
    const glm::mat4 at = glm::translate(glm::mat4(1.0f), player_->feet()) *
                         glm::rotate(glm::mat4(1.0f), -player_->yaw(), glm::vec3(0, 1, 0));
    for (glm::mat4& m : nodes) m = at * m;
    doll_ = std::make_unique<phys::Ragdoll>(world_, rig, people_->look(0).build, nodes, vel, phys::tag::kLimb);
    dollTime_ = 0.0f;
    aiming_ = false;
}

void Play::explosions() {
    for (const Cars::Blast& b : cars_.takeBlasts()) {
        particles_.burst(glm::dvec3(b.at));
        blasts_.push_back(b.at);
        if (!player_) continue;
        if (b.driven) {
            clearBoarding();
            player_->teleport(b.out);
            ++blownUp_;
        }
        const glm::vec3 away = player_->feet() - b.at;
        const float d = glm::length(glm::vec2(away.x, away.z));
        if (d > kBlastReach) continue;
        const glm::vec2 dir = d > 0.01f ? glm::vec2(away.x, away.z) / d : glm::vec2(1.0f, 0.0f);
        const float push = 4.0f + 8.0f * (1.0f - d / kBlastReach);
        knockPlayer(glm::vec3(dir.x * push, 3.0f + 0.5f * push, dir.y * push));
    }
}

// Lying until still (at least a moment), then up where the body lies.
void Play::updateDoll(float dt) {
    if (!doll_) return;
    dollTime_ += dt;
    if (!((dollTime_ > 2.5f && doll_->resting()) || dollTime_ > 7.0f)) return;
    const glm::vec3 h = doll_->hips();
    const float ground = world_.groundBelow(h.x, h.z, h.y + 1.0f, h.y - 3.0f);
    glm::vec3 feet;
    float yaw = 0.0f;
    animator_->takeOver(doll_->standFrame(ground, feet, yaw));
    upFront_ = !doll_->faceUp();
    getUp_ = upFront_ ? crowd::Walker::kGetUpFrontTime : crowd::Walker::kGetUpTime;
    doll_.reset();
    player_->teleport(feet + glm::vec3(0.0f, 0.02f, 0.0f));
    player_->face(yaw);
    lastYaw_ = yaw;
}

bool Play::shoot(const Camera& camera) {
    if (!player_ || !aiming_ || down() || cars_.driving() || boating()) return false;
    return fire(camera.pos, camera.forward());
}

bool Play::shootNearest() {
    if (!player_ || !crowd_ || down() || cars_.driving() || boating()) return false;
    const glm::vec3 from = player_->feet() + glm::vec3(0.0f, 1.4f, 0.0f);
    int best = -1;
    float bestD = 60.0f;
    glm::vec3 dir(0.0f);
    for (int i = 0; i < crowd_->count(); ++i) {  // the nearest one in sight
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

bool Play::fire(glm::vec3 from, glm::vec3 dir) {
    ++shots_;
    JPH::BodyID id;
    glm::vec3 point;
    const bool any = world_.castRay(from, dir, kShotRange, id, point);
    const float range = any ? glm::distance(from, point) : kShotRange;
    // Tyres first: the car bodies sit above them.
    std::vector<phys::Vehicle*> vs;
    cars_.vehicles(vs);
    traffic_.vehicles(vs);
    for (phys::Vehicle* v : vs)
        if (const int w = v->wheelOnRay(from, dir, range); w >= 0) {
            v->puncture(w);
            return true;
        }
    if (!any) return true;
    const std::uint64_t kind = world_.userData(id) & phys::tag::kKind;
    if ((kind == phys::tag::kPerson || kind == phys::tag::kLimb) && crowd_) {
        crowd_->hit(id, point, dir * kShotImpulse);
    } else if (kind == phys::tag::kCar) {
        JPH::BodyInterface& bi = world_.bodies();
        bi.AddImpulse(id, phys::toJolt(dir * kShotImpulse * 20.0f), JPH::RVec3(point.x, point.y, point.z));
        bi.ActivateBody(id);
    }
    return true;
}
