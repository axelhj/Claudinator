                                                                                              
                                                                                   
#pragma once

#include "rng.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace noise {

namespace detail {

// Neighbouring road and terrain samples usually fall in the same noise
// cell. Remember only its four hash-derived directions. Position, fade
// and interpolation are evaluated separately for every sample.
inline std::array<std::uint8_t,4> directions(std::uint64_t seed,int x,int z) {
    struct Cell {
        std::uint64_t seed;
        int x,z;
        std::array<std::uint8_t,4> dir;
        bool valid;
    };
    static constinit thread_local std::array<Cell,512> cells{};
    const auto key=seed ^ std::uint64_t(x)*157u ^ std::uint64_t(z)*317u;
    auto& cell=cells[key%cells.size()];
    // The slot is only a hint. Match both signed coordinates and the
    // complete seed, including octave and world, before reusing a cell.
    if (!cell.valid || cell.seed!=seed || cell.x!=x || cell.z!=z) {
        cell.seed=seed;
        cell.x=x;
        cell.z=z;
        for (int dx=0;dx<2;++dx) for (int dz=0;dz<2;++dz)
            cell.dir[2*dx+dz]=std::uint8_t(rng::hash(seed,x+dx,z+dz)&7u);
        cell.valid=true;
    }
    return cell.dir;
}

} // namespace detail

inline double gradient(std::uint64_t seed, glm::dvec2 p) {
    static constexpr double d = 0.70710678118654752;
    static constexpr std::array<glm::dvec2, 8> kDirs{{
        {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {d, d}, {-d, d}, {d, -d}, {-d, -d}}};
    const glm::dvec2 i = glm::floor(p);
    const glm::dvec2 f = p - i;
    const auto dir=detail::directions(seed,int(i.x),int(i.y));
    const auto corner = [&](int dx, int dz) {
        const glm::dvec2 g = kDirs[dir[2*dx+dz]];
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
