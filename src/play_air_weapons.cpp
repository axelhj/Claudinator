#include "play.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

bool Play::armedAircraft() const {
    const auto* aircraft = plane();
    return aircraft && gen::armed(aircraft->craft()) && !aircraft->crashed() && !down();
}

bool Play::firePayload() {
    if (!armedAircraft()) return false;
    return fireAircraft(plane()->heli() ? weapons::AirWeapon::Incendiary : weapons::AirWeapon::Bomb);
}

bool Play::fireAircraft(weapons::AirWeapon weapon) {
    using weapons::AirWeapon;
    if (!armedAircraft()) return false;
    const bool drop=weapon==AirWeapon::Bomb;
    if ((drop && plane()->heli()) || (weapon==AirWeapon::Incendiary && !plane()->heli())) return false;
    const bool ordnance=weapon!=AirWeapon::Cannon;
    auto& timer = ordnance ? missileCooldown_ : cannonCooldown_;
    if (timer > 0) return false;
    timer = drop ? 1.3f : ordnance ? .68f : .07f;
    const auto* aircraft = plane();
    const float side = leftRail_ ? -1.f : 1.f;
    const auto muzzle = aircraft->heli() ? glm::vec3(0, .66f, 3.38f) : glm::vec3(.39f, 1.67f, 6.27f);
    const auto rail = aircraft->heli() ? glm::vec3(side * 1.58f, 1.05f, 1.42f)
                                       : glm::vec3(side * 2.85f, 1.28f, .55f);
    const auto at = aircraft->worldPoint(drop ? glm::vec3(0,.35f,0) : ordnance ? rail : muzzle);
    const auto round = weapons::AirRound::launch(at, aircraft->forward(), aircraft->velocity(), weapon);
    airShots_.push_back({round, aircraft->id()});
    if (round.powered()) leftRail_ = !leftRail_;
    lastWeapon_ = ordnance ? weapons::Id::Rocket : weapons::Id::Machine;
    ++shots_;
    return true;
}

void Play::updateAirWeapons(float dt) {
    missileCooldown_ = std::max(0.f, missileCooldown_ - dt);
    cannonCooldown_ = std::max(0.f, cannonCooldown_ - dt);
    if (airShots_.empty()) return;
    const auto& island = plan_.island();
    const auto clearance = [&](glm::dvec3 p) {
        const glm::dvec2 xz(p.x, p.z);
        double y = island.inlandWaterLevel(xz).value_or(0.);
        // Outside the streamed collider ring the terrain still intercepts
        // rounds. Within it the exact road, bridge and terrain meshes win.
        if (!loaded(xz)) y = std::max(y, island.ground(xz));
        return p.y - y;
    };
    std::erase_if(airShots_, [&](AirShot& shot) {
        auto& round = shot.flight;
        for (double left = dt; left > 0 && round.alive();) {
            const auto start = round.position;
            const double step = std::min(left, 1. / 90.);
            round.advance(step);
            left -= step;
            const auto delta = round.position - start;
            if (glm::dot(delta, delta) < 1.e-12) continue;
            const auto dir = glm::vec3(glm::normalize(delta));
            JPH::BodyID body;
            glm::dvec3 hit;
            const bool solid = world_.sweepRound(start, round.position, shot.source, body, hit);
            const auto end = solid ? hit : round.position;
            if (clearance(end) <= 0.) {
                // Refine distant impacts to the slope and sea surface.
                auto a = start, b = end;
                for (int i = 0; i < 8; ++i) {
                    const auto mid = (a + b) * .5;
                    if (clearance(mid) > 0.) a = mid;
                    else b = mid;
                }
                hit = b;
                body = JPH::BodyID();
            } else if (!solid) {
                if (round.powered() && round.age < 3.)
                    particles_.stream(start, dir, float(glm::length(delta)));
                continue;
            }
            const auto point = glm::vec3(hit);
            if (round.weapon==weapons::AirWeapon::Incendiary || round.weapon==weapons::AirWeapon::Bomb) {
                const glm::dvec2 at(hit.x,hit.z);
                const double water=island.inlandWaterLevel(at).value_or(0.);
                if (hit.y<=water+.02 && island.ground(at)<water) {
                    particles_.impact(hit,{0,1,0});
                    // A water strike carries the report but leaves no soot column.
                    detonations_.push_back({hit,round.weapon==weapons::AirWeapon::Bomb});
                } else if (round.weapon==weapons::AirWeapon::Bomb) {
                    planes_.blast(point-dir*.06f,kBlastReach,body);
                    forces_.blast(hit,19.f,2.f);
                    battleImpact(at,true,true);
                } else { forces_.blast(hit,kBlastReach,.75f); incendiaryBurst(hit); }
            } else if (round.powered()) {
                planes_.blast(point - dir * .06f, kBlastReach, body);
                forces_.blast(hit,kBlastReach,1.f);
                rocketBurst(point);
            } else {
                if (!body.IsInvalid()) {
                    auto cannon = weapons::spec(weapons::Id::Machine);
                    cannon.joules = round.joules();
                    cannon.oomph *= std::sqrt(float(cannon.joules) / weapons::AirRound::kMuzzleEnergy);
                    resolveStrike(body, point, glm::vec3(start), dir, cannon, false);
                }
                particles_.impact(hit, dir);
            }
            return true;
        }
        return !round.alive();
    });
}

void Play::drawAirWeapons(std::vector<weapons::Draw>& out) const {
    for (const auto& shot : airShots_) {
        const auto& round = shot.flight;
        const auto dir = glm::vec3(glm::length(round.velocity)>.01 ? glm::normalize(round.velocity) : round.axis);
        const auto up = std::abs(dir.y) < .99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const auto rotation = glm::inverse(glm::lookAt(glm::vec3(0), dir, up));
        using weapons::AirWeapon;
        using weapons::Visual;
        const auto model = round.weapon==AirWeapon::Bomb ? Visual::Bomb :
                           round.weapon==AirWeapon::Incendiary ? Visual::Incendiary :
                           round.powered() ? Visual::Missile : Visual::Tracer;
        out.push_back({weapons::Id::Count, round.position, rotation, 0.f, model});
    }
}
