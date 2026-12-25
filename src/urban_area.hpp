                                                                               
#pragma once
#include "noise.hpp"
#include "rng.hpp"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <vector>
namespace town {
struct UrbanCircle { glm::dvec2 centre; double radius; };
inline std::vector<UrbanCircle> urbanAreas(std::uint64_t seed, glm::dvec2 centre, double radius) {
    constexpr double cell = 2048.0;
    Rng random(rng::hash(seed, 0xC12C1E, int(std::floor(centre.x)), int(std::floor(centre.y))));
    const double core = std::clamp(radius * .60, .3 * cell, 1.5 * cell);
    std::vector<UrbanCircle> circles{{centre, core}};
    for (int i = 0; i < 16; ++i) {
        const double r = std::min(double(random.uniform(.3f, 1.5f)) * cell, radius * .65);
        const double angle = i * 2.399963229728653 + random.uniform(-.25f, .25f);
        const double reach = std::min(radius - r, .7 * (core + r)) * random.uniform(.75f, 1.0f);
        circles.push_back({centre + reach * glm::dvec2(std::cos(angle), std::sin(angle)), r});
    }
    // Separate fingers of development overlap along commuter corridors. Leave
    // wedges of open land between them instead of drawing one large disc.
    if (radius > 7000.) {
        const double turn = random.uniform(0,6.28f);
        for (int spoke = 0; spoke < 10; ++spoke) {
            double angle = turn + spoke*.62832 + random.uniform(-.13f,.13f);
            const double reach = radius*random.uniform(.76f,1.f);
            for (double d = 4200.; d < reach; d += 1850.) {
                angle += random.uniform(-.065f,.065f);
                const auto p = centre + d*glm::dvec2(std::cos(angle),std::sin(angle));
                circles.push_back({p,random.uniform(1780.f,2930.f)});
            }
        }
    }
    return circles;
}
inline float urbanCoverage(std::uint64_t seed, const std::vector<UrbanCircle>& circles, glm::dvec2 p) {
    double edge = -1e9;
    for (const auto& circle : circles) edge = std::max(edge, circle.radius - glm::distance(p, circle.centre));
    if (edge < -250) return 0;
    if (edge > 250) return 1;
    edge += 120 * noise::fbm(rng::hash(seed, 0xE06E), p / 330.0, 3);
    return float(glm::smoothstep(-110.0, 110.0, edge));
}
}                   
