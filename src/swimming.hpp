#pragma once

#include "fx/particles.hpp"
#include "player.hpp"
#include "sea.hpp"
#include "terrain.hpp"

namespace phys {

inline std::optional<double> swimSurface(const terrain::Island& land, glm::dvec2 xz, float seconds) {
    const auto inland = land.inlandWaterLevel(xz);
    if (!inland && land.shore(xz) >= 0.0) return {};
    const double level = inland ? *inland : sea::height(xz,seconds);
    if (level - land.ground(xz) < 1.1) return {};
    return level;
}

inline void stepSwimmer(Player& player, const PlayerInput& input, float dt,
                        std::optional<double> surface, fx::Particles& particles) {
    const auto stroke = [&] { return int(player.swimDistance() / .84f); };
    const bool entry = !player.swimming();
    const int before = stroke();
    player.step(input,dt,surface);
    if (!surface || !player.swimming() || (!entry && before == stroke())) return;
    auto at = player.position();
    at.y = *surface;
    if (!entry) {
        const double side = stroke() % 2 ? .35 : -.35;
        at += glm::dvec3(std::cos(player.yaw()),0,std::sin(player.yaw())) * side;
    }
    particles.splash(at,entry);
}

}
