#pragma once

#include "airfields.hpp"
#include "noise.hpp"

namespace town {

inline constexpr int kAirfieldHalfSites = 1937;
inline constexpr double kAirfieldPitch = 420.0;

inline double showcaseRelief(std::uint64_t seed, glm::dvec2 p) {
    const double hills = noise::fbm(seed, p / 1550.0, 3);
    const double ridges = noise::ridged(seed ^ 42, p / 4200.0, 3);
    return 125.0 + 100.0 * hills + 170.0 * ridges * ridges;
}

inline Airfield showcaseAirfield(std::uint64_t seed, glm::ivec2 site) {
    Rng r(rng::hash(seed, 0xA17, site.x, site.y));
    const double angle = r.uniform(-0.15f, 0.15f);
    const glm::dvec2 along(std::cos(angle), std::sin(angle));
    const glm::dvec2 centre = (glm::dvec2(site) + 0.5) * kAirfieldPitch +
                              glm::dvec2(r.uniform(-19.0f, 19.0f), r.uniform(-19.0f, 19.0f));
    return {.centre = centre, .along = along, .side = {-along.y, along.x},
            .length = r.uniform(260.0f, 285.0f), .width = 28.0,
            .height = showcaseRelief(seed, centre)};
}

inline double showcaseAirportGround(std::uint64_t seed, glm::dvec2 p) {
    const auto site = glm::ivec2(glm::floor(p / kAirfieldPitch));
    const double height = showcaseRelief(seed, p);
    if (glm::any(glm::greaterThanEqual(site, glm::ivec2(kAirfieldHalfSites))) ||
        glm::any(glm::lessThan(site, glm::ivec2(-kAirfieldHalfSites)))) return height;
    const auto field = showcaseAirfield(seed, site);
    const auto q = field.local(p);
    const glm::dvec2 outside = glm::max(glm::dvec2(std::abs(q.x) - field.length * 0.5 - 8.0,
        std::max(-q.y - field.apronFrom() - 6.0, q.y - field.apronTo() - 6.0)), 0.0);
    return glm::mix(field.height, height, glm::smoothstep(0.0, 16.0, glm::length(outside)));
}

}  // namespace town
