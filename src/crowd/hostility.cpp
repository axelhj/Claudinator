#include "crowd/crowd.hpp"

#include "traffic/traffic.hpp"

namespace crowd {
namespace {
glm::vec3 feet(const Walker& w, float y) {
    return {w.pos().x, y, w.pos().y};
}
}

void Crowd::provoke(glm::vec3 at) {
    for (Person& p : people_)
        if (p.burning <= 0.0f && !p.incapacitated && p.weapon != weapons::Id::Count &&
            glm::distance(feet(p.walker, p.y), at) < 22.0f)
            p.hostility = 8.0f;
}

void Crowd::updateHostility(Person& p, Threats& t, glm::vec3 player, float dt, traffic::Traffic* chase, const CarTarget* carTarget) {
    p.punch = std::max(0.0f, p.punch - dt);
    t.pursuit = glm::vec2(1e9f);
    t.pursuitStop = 0.0f;
    if (p.burning > 0.0f || p.weapon == weapons::Id::Count) {
        p.carResponse.cancel();
        if (assaultOwner_ && *assaultOwner_ == p.id) assaultOwner_.reset();
        return;
    }
    const glm::vec2 to = p.walker.pos() - t.player;
    const float d = glm::length(to);
    const bool aimed = d > .1f && d < 24.0f && glm::dot(to / d, t.aim) > .985f;
    const bool alarm = glm::distance(t.alarm, p.walker.pos()) < 11.0f && d < 32.0f;
    if (aimed || alarm) p.hostility = 8.0f;
    if (d > 100.0f) p.hostility = 0.0f;
    if (d > 35.0f) p.hostility = std::max(0.0f, p.hostility - dt);
    p.nextShot -= dt;
    p.recoil *= std::exp(-13.0f * dt);
    if (p.hostility <= 0.0f || p.walker.down()) { p.carResponse.cancel(); return; }
    const glm::vec3 at = feet(p.walker, p.y);
    if (carTarget && (d < 12.0f || p.carResponse.arrived() || p.carResponse.sequence())) {
        p.carResponse.update(carTarget, at, dt, !assaultOwner_ || *assaultOwner_ == p.id);
        const auto door = carTarget->door();
        t.pursuit = {door.x, door.z};
        t.pursuitStop = p.carResponse.arrived() ? 1.15f : .45f;
        if (p.carResponse.punch()) p.punch = .3f;
        if (!p.carResponse.sequence() && !p.carResponse.exit() && assaultOwner_ && *assaultOwner_ == p.id)
            assaultOwner_.reset();
        if (p.carResponse.sequence() || p.carResponse.exit()) {
            assaultOwner_ = p.id;
            const auto& sequence = p.carResponse.sequence();
            carInteraction_ = CarInteraction{*carTarget, sequence ? sequence->door() : 1.0f,
                                            sequence ? sequence->driver() : std::nullopt, p.carResponse.exit()};
        }
        return;
    }
    p.carResponse.cancel();
    if (assaultOwner_ && *assaultOwner_ == p.id) assaultOwner_.reset();
    if (chase) {
        if (const auto door = chase->chaseDoor(at)) {
            p.tookCar = chase->boardHostile(at, p.variant);
            t.pursuit = {door->x, door->z};
            t.pursuitStop = .7f;
            return;
        }
    }

    t.pursuit = t.player;
    const glm::vec3 toChest = player + glm::vec3(0, 1.15f, 0) - (at + glm::vec3(0, 1.34f, 0));
    const float reach = glm::length(toChest);
    if (reach > 21.0f || reach < .35f) return;
    const glm::vec3 dir = toChest / reach;
    const glm::vec3 muzzle = at + glm::vec3(0, 1.34f, 0) + dir * .42f;
    JPH::BodyID body;
    glm::vec3 hit;
    if (world_.castRay(muzzle, dir, std::max(0.01f, reach - .75f), body, hit)) return;
    if (d < 1.35f && std::abs(player.y - p.y) < 1.5f) {
        t.pursuitStop = .95f;
        if (p.nextShot <= 0) { p.nextShot = .8f; p.punch = .3f; meleeDamage_ += .08f; }
        return;
    }
    t.pursuitStop = 10.0f;
    if (p.nextShot > 0.0f) return;
    Rng shot(rng::hash(seed_, p.id, ++shotSerial_));
    p.nextShot = shot.uniform(.52f, 1.2f);
    p.recoil = weapons::spec(p.weapon).recoil;
    const glm::vec3 error(shot.uniform(-.17f, .17f), shot.uniform(-.10f, .10f), shot.uniform(-.17f, .17f));
    if (shots_.size() < 32) shots_.push_back({p.weapon, muzzle, glm::normalize(dir + error)});
}

void Crowd::weaponsDraws(std::vector<weapons::Draw>& out) const {
    std::vector<glm::mat4> joints;
    for (const Person& p : people_) {
        if (p.hostility <= 0.0f || p.walker.down() || p.carResponse.arrived() || p.punch > 0) continue;
        joints.clear();
        p.animator.skin(p.walker.yaw(), joints);
        out.push_back({p.weapon, glm::dvec3(feet(p.walker, p.y)), joints.back()});
    }
}

int Crowd::hostiles() const {
    return int(std::count_if(people_.begin(), people_.end(), [](const Person& p) { return p.hostility > 0.0f; }));
}

}                    
