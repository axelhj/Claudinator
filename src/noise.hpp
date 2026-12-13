                                                                                              
                                                                                   
#pragma once

#include "rng.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace noise {

                                                                                                
inline double gradient(std::uint64_t seed, glm::dvec2 p) {
    static constexpr double d = 0.70710678118654752;
    static constexpr std::array<glm::dvec2, 8> kDirs{{
        {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {d, d}, {-d, d}, {d, -d}, {-d, -d}}};
    const glm::dvec2 i = glm::floor(p);
    const glm::dvec2 f = p - i;
    const int ix = static_cast<int>(i.x), iz = static_cast<int>(i.y);
    const auto corner = [&](int dx, int dz) {
        const glm::dvec2 g = kDirs[rng::hash(seed, ix + dx, iz + dz) & 7u];
        return glm::dot(g, f - glm::dvec2(dx, dz));
    };
    const auto fade = [](double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); };
    const double u = fade(f.x), v = fade(f.y);
    const double a = glm::mix(corner(0, 0), corner(1, 0), u);
    const double b = glm::mix(corner(0, 1), corner(1, 1), u);
    return std::clamp(glm::mix(a, b, v) * 1.41421356, -1.0, 1.0);
}

                                                                                           
                                          
inline double fbm(std::uint64_t seed, glm::dvec2 p, int octaves) {
    double sum = 0.0, amp = 1.0, total = 0.0;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * gradient(rng::hash(seed, o), p);
        total += amp;
        amp *= 0.5;
        p = p * 2.0 + glm::dvec2(17.3, -9.1);                                                
    }
    return sum / total;
}

                                                                       
inline double ridged(std::uint64_t seed, glm::dvec2 p, int octaves) {
    double sum = 0.0, amp = 1.0, total = 0.0;
    for (int o = 0; o < octaves; ++o) {
        const double r = 1.0 - std::abs(gradient(rng::hash(seed, o), p));
        sum += amp * r * r;
        total += amp;
        amp *= 0.5;
        p = p * 2.0 + glm::dvec2(17.3, -9.1);
    }
    return sum / total;
}

}                    
