// Seeded 2D gradient noise (pure, doubles). Lattice gradients come from rng::hash and a fixed
// table of 8 directions (no trig), so results are bit-identical on every platform.
#pragma once

#include "rng.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace noise {

// Gradient noise in about [-1, 1], 0 at lattice points, continuous with continuous derivatives.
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

// Fractal sum: octaves at doubling frequency and halving amplitude, normalised to [-1, 1].
// `p` is in units of the base wavelength.
inline double fbm(std::uint64_t seed, glm::dvec2 p, int octaves) {
    double sum = 0.0, amp = 1.0, total = 0.0;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * gradient(rng::hash(seed, o), p);
        total += amp;
        amp *= 0.5;
        p = p * 2.0 + glm::dvec2(17.3, -9.1);  // shift so octaves don't share lattice points
    }
    return sum / total;
}

// Ridged fractal in [0, 1]: sharp crests where the noise crosses zero.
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

}  // namespace noise
