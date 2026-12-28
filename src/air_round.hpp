#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace weapons {

// Game-space projectiles. Each visible round retains the aircraft's launch
// velocity, then moves independently of later steering and camera changes.
struct AirRound {
    glm::dvec3 position, velocity, axis;
    bool missile;
    double age = 0.;

    static constexpr double kMuzzleSpeed = 860.;
    static constexpr double kCannonLife = 3.2;
    static constexpr double kMissileLife = 6.;
    static constexpr int kMuzzleEnergy = 12500;

    static AirRound launch(glm::dvec3 at, glm::dvec3 forward, glm::dvec3 inherited, bool missile) {
        return {at, inherited + forward * (missile ? 78. : kMuzzleSpeed), forward, missile};
    }
    bool alive() const { return age < (missile ? kMissileLife : kCannonLife); }
    int joules() const {
        return int(std::lround(kMuzzleEnergy * glm::dot(velocity, velocity) / (kMuzzleSpeed * kMuzzleSpeed)));
    }
    void advance(double dt) {
        const auto start = velocity;
        if (missile && age < 3.) velocity += axis * (235. * std::min(dt, 3. - age));
        velocity.y -= 9.81 * dt;
        velocity /= 1. + (missile ? .00019 : .00083) * glm::length(velocity) * dt;
        position += (start + velocity) * (.5 * dt);
        age += dt;
    }
};

}
