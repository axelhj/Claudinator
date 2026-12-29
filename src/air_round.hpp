#pragma once

#include "weapons.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace weapons {

enum class AirWeapon { Cannon, Missile, Incendiary, Bomb };

struct AirHit { glm::dvec3 at; AirWeapon weapon; };

constexpr Visual airVisual(AirWeapon weapon) {
    return weapon==AirWeapon::Bomb ? Visual::Bomb : weapon==AirWeapon::Incendiary ? Visual::Incendiary :
           weapon==AirWeapon::Missile ? Visual::Missile : Visual::Tracer;
}

// Game-space projectiles. Each visible round retains the aircraft's launch
// velocity, then moves independently of later steering and camera changes.
struct AirRound {
    glm::dvec3 position, velocity, axis;
    AirWeapon weapon;
    bool powered() const { return weapon==AirWeapon::Missile || weapon==AirWeapon::Incendiary; }
    double age = 0.;

    static constexpr double kMuzzleSpeed = 860.;
    static constexpr double kCannonLife = 3.2;
    static constexpr double kMissileLife = 6.;
    static constexpr int kMuzzleEnergy = 12500;

    static AirRound launch(glm::dvec3 at, glm::dvec3 forward, glm::dvec3 inherited, AirWeapon weapon) {
        if (weapon==AirWeapon::Bomb) return {at,inherited,forward,weapon};
        const double speed=weapon==AirWeapon::Cannon ? kMuzzleSpeed : 78.;
        return {at,inherited + forward*speed,forward,weapon};
    }
    bool alive() const { return age < (powered() ? kMissileLife : weapon==AirWeapon::Bomb ? 120. : kCannonLife); }
    int joules() const {
        return int(std::lround(kMuzzleEnergy * glm::dot(velocity, velocity) / (kMuzzleSpeed * kMuzzleSpeed)));
    }
    bool breaksCladding() const { return weapon==AirWeapon::Cannon && joules()>=3500; }
    void advance(double dt) {
        const auto start = velocity;
        if (powered() && age < 3.) velocity += axis * (235. * std::min(dt, 3. - age));
        velocity.y -= 9.81 * dt;
        velocity /= 1. + (powered() ? .00019 : weapon==AirWeapon::Bomb ? .0001 : .00083) * glm::length(velocity) * dt;
        position += (start + velocity) * (.5 * dt);
        age += dt;
    }
};

}
