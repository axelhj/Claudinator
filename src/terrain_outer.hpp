#pragma once

#include "noise.hpp"
#include "rng.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace terrain::outer {

inline constexpr double kPitch = 128000.0;
inline constexpr double kCore = 115000.0;

inline glm::dvec2 centre(std::uint64_t seed, glm::ivec2 cell) {
    Rng r(rng::hash(seed, 0xA712, cell.x, cell.y));
    const double x = r.uniform(.28f, .72f);
    const double z = r.uniform(.28f, .72f);
    return (glm::dvec2(cell) + glm::dvec2(x, z)) * kPitch;
}

inline double shore(std::uint64_t seed, glm::dvec2 at) {
    if (glm::dot(at, at) < kCore * kCore) return -1e9;
    const auto key = glm::ivec2(glm::floor(at / kPitch));
    double best = -1e9;
    for (int z = -1; z <= 1; ++z)
        for (int x = -1; x <= 1; ++x) {
            const auto cell = key + glm::ivec2(x, z);
            const auto c = centre(seed, cell);
            const auto salt = rng::hash(seed, 0xC0457, cell.x, cell.y);
            const double radius = Rng(salt).uniform(39500.0f, 58500.0f);
            if (glm::length(c) < kCore + radius + 10000.0) continue;
            const auto q = at - c;
            const double distance = glm::length(q);
            const double broad = radius - distance;
            if (broad < std::max(-16000.0, best - 8500.0)) continue;
            const double bays = 5100.0 * noise::fbm(salt, q / 22000.0, 3) +
                                2400.0 * noise::fbm(salt ^ 0x11DE, q / 4800.0, 3);
            best = std::max(best, broad + bays);
        }
    return best;
}

inline double continentalShore(std::uint64_t seed, glm::dvec2 at, glm::dvec2 mainland, glm::dvec2 inland) {
    const glm::dvec2 across(-inland.y, inland.x), delta = at - mainland;
    const glm::dvec2 local(glm::dot(delta, inland), glm::dot(delta, across));
    if (local.x < 8000.0 || local.x > 490000.0 || std::abs(local.y) > 250000.0) return -1e9;

                                                                                     
                                       
    const glm::dvec2 q = local - glm::dvec2(210000.0, 0.0);
    const auto salt = rng::hash(seed, 0xC047);
    double coast = (1.0 - glm::length(q / glm::dvec2(201000.0, 151000.0))) * 151000.0;
    if (coast > -24000.0)
        coast += 18000.0 * noise::fbm(salt, local / 46500.0, 3) + 5800.0 * noise::fbm(salt + 1, local / 16300.0, 3);
    coast = std::min(coast, local.x - 8000.0);
    constexpr std::array<glm::dvec2, 3> islands{{{142000.0, 194000.0}, {266000.0, -192000.0}, {440000.0, 58000.0}}};
    for (std::size_t i = 0; i < islands.size(); ++i) {
        const glm::dvec2 offset = local - islands[i];
        const double radius = Rng(rng::hash(salt, i)).uniform(17000.0f, 27500.0f);
        const double base = radius - glm::length(offset);
        if (base > -12000.0)
            coast = std::max(coast, base + 3300.0 * noise::fbm(rng::hash(salt, i, 1), offset / 8500.0, 3));
    }
    return coast;
}

inline Sample sample(std::uint64_t seed, glm::dvec2 at, double coast, double seabed, double relief) {
    Sample s;
    s.shore = coast;
    s.weight[0] = 1.0;
    s.height = seabed;
    if (coast > 0.0) {
        const double high = glm::smoothstep(-.22, .45, noise::fbm(rng::hash(seed, 0xA715), at / 21000.0, 3));
        const double rugged = noise::ridged(rng::hash(seed, 0xA716), at / 3600.0, 4);
        const double height = 13.0 + 100.0 * high + 230.0 * high * high * rugged;
        s.height = 9.0 * glm::smoothstep(0.0, 580.0, coast) +
                   height * glm::smoothstep(40.0, 2300.0, coast);
        s.weight = {1.0 - high, high * (1.0 - high), high * high};
        if (relief > 0.0) {
            const auto salt = rng::hash(seed, 0xA717);
            const double hills = glm::smoothstep(-.6, .6, noise::fbm(salt, at / 4300.0, 3));
            const double upland = glm::smoothstep(-.27, .33, noise::fbm(salt + 1, at / 29000.0, 3));
            const double ridge = noise::ridged(salt + 2, at / glm::dvec2(9200.0, 5400.0), 4);
            const double crest = glm::smoothstep(.42, .90, ridge) * upland * upland;
            const double inland = glm::smoothstep(500.0, 4400.0, coast) * relief;
            // Dry ranges have shorter, eroded summits. Leave the low rolling
            // land between ranges available for farms and climbing suburbs.
            const double dry = glm::smoothstep(.05, .52, noise::fbm(salt + 3, at / 43000., 2));
            const double ribs = noise::ridged(salt + 4, at / glm::dvec2(720., 1750.), 2);
            const double cliffs = glm::smoothstep(.28, .69, crest + .09 * (ribs - .5));
            const double peaks = 485. * crest + cliffs * (90. + 160. * std::max(0., ribs - .35));
            s.height += inland * (95.0 * hills + peaks * (1. - .48 * dry));
            const double rock = crest * inland;
            s.weight = {s.weight[0] * (1.0 - rock), s.weight[1] * (1.0 - rock),
                        glm::mix(s.weight[2], 1.0, rock)};
        }
    }
    return s;
}

}                             
