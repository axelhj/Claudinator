#include "play.hpp"
#include "air_travel.hpp"
#include "gen/sandwich.hpp"
#include "gen/armoury.hpp"
#include "swimming.hpp"

#include <algorithm>
#include <cmath>

bool Play::inArmoury(bool counterOnly) const {
    if (!onFoot() || climb_ || interior_) return false;
    const auto feet=player_->position();
    const auto here=grid::cellAt(feet.x,feet.z);
    const auto it=cells_.find(grid::key(here));
    if (it==cells_.end() || !it->second.loaded) return false;
    for (const auto& p:it->second.buildings) {
        if (!gen::armoury::fits(p)) continue;
        const auto site=gen::armoury::locate(p);
        const auto q=site.local(feet,grid::cellOrigin(here));
        if (counterOnly ? site.counter(q) : site.inside(q)) return true;
    }
    return false;
}

bool Play::buyWeapon(weapons::Id id) {
    if (!inArmoury(true) || !inventory_.purchase(id)) return false;
    aiming_=false;
    equipped_=true;
    return true;
}

bool Play::inSandwichShop(bool counterOnly) const {
    if (!onFoot() || climb_ || interior_) return false;
    const auto feet=player_->position();
    for (const auto& [key,cell] : cells_) {
        if (!cell.loaded) continue;
        for (auto i:cell.towers)
            if (gen::inTowerShop(plan_.airfields()[i],feet,counterOnly)) return true;
        for (std::size_t i=0;i<cell.buildings.size();++i) {
            const auto& p=cell.buildings[i];
            if (p.fuel && !cell.buildingBodies[i].empty() && gen::inShop(p,grid::cellOrigin(cell.cell),feet,counterOnly))
                return true;
        }
    }
    return false;
}

bool Play::buySandwich() {
    if (health_>=1.f || !inSandwichShop(true)) return false;
    health_=std::min(1.f,health_+.5f);
    return true;
}

void Play::hurtPlayer(float damage) {
    if (!player_ || spawnPending_ || health_ <= 0.0f || damage <= 0.0f) return;
    health_ = std::max(0.0f, health_ - damage);
    if (health_ > 0.0f) return;
    // A fatal blast may have damaged structures earlier in this same tick.
    settleClaims();
    duty_.standDown();
    ++deaths_;
    deathAge_ = 0.0f;
    knockPlayer({0.0f, 1.0f, 0.0f});
    aiming_ = false;
}

bool Play::hitByShot(glm::vec3 from, glm::vec3 dir, float reach, float damage, weapons::Id weapon) {
    if (!player_ || spawnPending_ || health_ <= 0.0f) return false;
    const glm::vec3 chest = (cars_.driving() || flying() || boating() ? focus_ : player_->feet()) + glm::vec3(0, 1.15f, 0);
    const float along = glm::dot(chest - from, dir);
    glm::vec3 gap = from + along * dir - chest;
    gap.y *= .55f;
    const bool aimed = along > 0.f && along <= reach && glm::length(gap) <= .42f;
    JPH::BodyID body;
    glm::vec3 hit;
    if (world_.castRay(from, dir, aimed ? std::max(along - .42f, 0.f) : reach, body, hit)) {
        if (strikeResident(body,false)) return false;
        if ((world_.userData(body) & phys::tag::kKind) == phys::tag::kCar)
            bulletHit(body, hit, dir, weapons::spec(weapon));
        const auto style=fences_.shoot(body,dir);
        if (style) particles_.impact(glm::dvec3(hit),dir,gen::flammable(*style) ? fx::Kind::Splinter : fx::Kind::Spark);
        else if (const auto material=hitMaterial(body,glm::dvec3(hit)); material!=fx::Kind::Blood)
            particles_.impact(glm::dvec3(hit),dir,material);
        return false;
    }
    if (!aimed) return false;
    particles_.impact(glm::dvec3(from + along * dir),dir,fx::Kind::Blood);
    hurtPlayer(damage);
    return true;
}

float Play::deathFade() const {
    return health_ <= 0.0f ? std::min(deathAge_ / .8f, 1.0f) : fadeIn_;
}

void Play::updateHealth(float dt) {
    fadeIn_ = std::max(fadeIn_ - dt, 0.0f);
    if (health_ > 0.0f) return;
    drive_ = {.handbrake = true, .brake = true};
    deathAge_ += dt;
    if (deathAge_ < 1.5f || spawnPending_) return;
    if (town::travel::needsRemoteRespawn(plan_)) return; // WorldTravel is preparing the chart hub.

    glm::dvec2 plaza = plan_.startCentre();
    const glm::dvec2 at(focus_.x, focus_.z);
    float facing = 0.0f;
    for (const town::Plot& p : plan_.plots())
        if (p.square && glm::distance(at, p.centre) < glm::distance(at, plaza)) {
            plaza = p.centre;
            facing = float(std::atan2(p.front.x, -p.front.y));
        }
    spawn(plaza, facing);
}

void Play::updateFireDamage(const std::vector<fx::Source>& fires, float dt) {
    float exposure = 0.0f;
    const glm::dvec3 centre(focus_ + glm::vec3(0, .8f, 0));
    for (const fx::Source& fire : fires) {
        const float reach = float(glm::distance(centre, fire.at));
        exposure = std::max(exposure, fire.fire * std::clamp(1.0f - reach / 3.2f, 0.0f, 1.0f));
    }
    hurtPlayer(exposure * .45f * dt);
}

void Play::stepPlayer(const phys::PlayerInput& input) {
    if (descent_.active()) return stepDescent(input.move);
    if (stepLadder()) return;
    const bool grounded = player_->onGround();
    const float fall = -player_->velocity().y;
    const auto at = player_->position();
    const auto surface=phys::swimSurface(plan_.island(),{at.x,at.z},waterTime_.value_or(float(time_)));
    const bool guided=interior_ && interior_->jump && interior_->jump->step(*player_,interior_->plan);
    if (!guided) {
        if (interior_ && interior_->jump) interior_->jump.reset();
        phys::stepSwimmer(*player_,input,phys::World::kStep,surface,particles_);
        if (player_->swimming()) {
            aiming_=false;
            if (fall>14.f) hurtPlayer((fall-14.f)*.05f);
            return;
        }
    }
    const auto v = player_->velocity();
    if (!surface && !player_->onGround() && v.y < -6.25f && !doll_) {
        knockPlayer(v);
        if (doll_) {
            fallPeak_ = -v.y;
            const float yaw = player_->yaw();
            doll_->tumble({-3.8f * std::cos(yaw), .65f, -3.8f * std::sin(yaw)});
        }
    }
    if (!grounded && player_->onGround()) hurtPlayer(std::max(0.0f, (fall - 8.5f) * .075f));
}
