#pragma once

#include "noise.hpp"
#include "rng.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace terrain {

inline constexpr float kAlpineGrassLimit = 1150.0f;

struct Massif {
    static constexpr double kReach = 6200.0;
    glm::dvec2 summit{}, valley{}, axis{1.0, 0.0};
    bool placed = false;

                                                                         
    bool reserves(glm::dvec2 at, double margin = 0.0) const {
        if (!placed) return false;
        const auto top = at - summit, floor = at - valley;
        const double upper = 4400.0 + margin, approach = 1400.0 + margin;
        return glm::dot(top, top) < upper * upper || glm::dot(floor, floor) < approach * approach;
    }

    double rise(std::uint64_t seed, glm::dvec2 at) const {
        const auto delta = at - summit;
        if (!placed || glm::dot(delta, delta) >= kReach * kReach) return 0.0;
        const glm::dvec2 across(-axis.y, axis.x);
        const glm::dvec2 p(glm::dot(delta, axis), glm::dot(delta, across));
        const double radius = glm::length(p);
        const double bearing = std::atan2(p.y, p.x);
                                                                                    
        const double fan = bearing + 0.27 * radius / kReach;
        const double ribs = std::abs(std::cos(2.5 * fan + 0.38 * std::sin(3.0 * fan)));
        const double flank = 3550.0 + 800.0 * std::cos(bearing) + 850.0 * ribs;
        const double face = std::max(0.0, 1.0 - radius / flank);
        const double skirt = 1.0 - glm::smoothstep(2300.0, kReach, radius);
        const double gullies = noise::ridged(rng::hash(seed, 0xA138), p / 410.0, 3);
        const double erosion = glm::smoothstep(0.0, 700.0, radius) * (1.0 - glm::smoothstep(2700.0, 4400.0, radius));
        const double couloir = (1.0 - ribs) * (1.0 - ribs);
        const double upperCut = 340.0 * couloir * glm::smoothstep(0.0, 400.0, radius) * face;
        return 2340.0 * face * face - upperCut + skirt * (150.0 - 150.0 * erosion * gullies);
    }
};

}                      
