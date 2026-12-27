#pragma once

#include "noise.hpp"
#include "rng.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace terrain {

inline constexpr float kAlpineGrassLimit = 1150.0f;

struct Massif {
    static constexpr double kReach = 6200.0;
    glm::dvec2 summit{}, valley{}, axis{1.0, 0.0};
    bool placed = false;
    static constexpr int kSamples = 257;
    static constexpr double kPitch = 38.;
    std::vector<float> incision{};
    void erode(std::uint64_t seed);
    double cutAt(glm::dvec2 local) const;

                                                                         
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

        const double spur = noise::ridged(rng::hash(seed, 0xA139), {radius / 750., ribs * 4.}, 3);
        const double ribsHeight = erosion * face * (190. * spur - 60. * gullies);
        double rock = 2340.0 * face * face - upperCut + ribsHeight;
        if (radius < 4200.) {


            const double flute = noise::ridged(rng::hash(seed, 0xA13A), {p.x / 550., p.y / 145.}, 3);
            for (int i = -4; i <= 4; ++i) {
                Rng r(rng::hash(seed, 0xA13B, i));
                const double across = 590. * i + r.uniform(-110, 110);
                const double depth = r.uniform(-570, 260) + .13 * across;
                const double peak = 2190. - 175. * std::abs(i) + r.uniform(-280, 220);
                const double x = p.x - depth, y = p.y - across + .19 * x;
                const double d = std::max(.82 * std::abs(x) + .53 * std::abs(y), 1.28 * std::abs(y) + .24 * std::abs(x));
                const double wall = peak - d * 1.68;
                const double apron = .61 * peak - .63 * d;
                rock = std::max(rock, std::max(wall, apron) + (flute - .6) * 185.);
            }
            const double ledge = glm::smoothstep(80., 340., rock) * (1. - glm::smoothstep(370., 520., rock));
            rock += ledge * 95. * glm::smoothstep(.2, .8, spur);

            // Fractured beds form irregular shelves. A second fault family
            // incises steep slots across the shelves before runoff is routed.
            const double mask = glm::smoothstep(185.,460.,rock)*glm::smoothstep(70.,280.,radius)
                              * (1.-glm::smoothstep(2950.,4020.,radius));
            if (mask>0.) {
                const double bend=noise::gradient(rng::hash(seed,0xA13C),p/535.);
                const glm::dvec2 fault(p.x+.24*p.y,p.y-.26*p.x+65.*bend);
                const double joint=noise::gradient(rng::hash(seed,0xA13D),fault/glm::dvec2(410.,145.));
                const double rift=1.-glm::smoothstep(.0,.24,std::abs(joint));
                const double beds=glm::fract((rock+.16*p.x+47.*bend)/115.);
                const double step=glm::smoothstep(.24,.74,beds)-beds;
                rock+=mask*(69.*step+36.*bend-(36.+57.*spur)*rift);
            }
        }
        return rock + skirt * (150.0 - 150.0 * erosion * gullies) - cutAt(p);
    }
};

}                      
