#pragma once

#include "noise.hpp"
#include "terrain.hpp"

#include <cmath>

namespace terrain::shore_detail {

// A stream's rounded berm must end at the lake. Inside the shoreline
// the channel can deepen the basin but cannot build a dam across it.
inline double channelBed(glm::dvec2 p,double h,const Watershed& rivers,const Ponds* lakes) {
    const auto basin=lakes ? lakes->shapeGround(p,h) : h;
    const auto channel=rivers.shapeGround(p,basin);
    return lakes && channel>basin && lakes->at(p) ? basin : channel;
}

inline double terraces(std::uint64_t seed, glm::dvec2 p, double height, double weight) {
    if (weight <= 0.0) return height;
    const double grain = noise::fbm(rng::hash(seed, 0x112), p / 56.0, 3);
    const double phase = 0.9 * grain;
    constexpr double lift = 2.45;
    const double band = (height + phase) / lift;
    const double floor = std::floor(band), fraction = band - floor;
    const double shelves = lift * (floor + 0.42 * fraction + 0.58 * glm::smoothstep(0.61, 0.93, fraction)) - phase;
    return glm::mix(height, shelves, weight * glm::smoothstep(-0.2, 0.28, grain));
}

inline double ground(std::uint64_t seed, glm::dvec2 p, const Sample& base, const std::optional<town::Lake>& lake) {
    const double h = base.height;
    const double coastal = glm::smoothstep(4.0, 11.0, h) * (1.0 - glm::smoothstep(25.0, 50.0, h)) *
        (1.0 - glm::smoothstep(52.0, 180.0, base.shore)) *
        glm::smoothstep(0.18, 0.63, base.weight[std::size_t(Landscape::Mountains)]);
    double bank = 0.0;
    if (lake && h > lake->surface + 1.8 && h < lake->surface + 23.0 &&
        glm::all(glm::greaterThan(p, lake->lo - 55.0)) && glm::all(glm::lessThan(p, lake->hi + 55.0))) {
        const double rise = h - lake->surface;
        for (const glm::dvec2 d : {glm::dvec2(36.0, 0), {-36.0, 0}, {0, 36.0}, {0, -36.0}})
            bank = std::max(bank, glm::smoothstep(0.0, 5.0, lake->depth(p + d)));
        bank *= glm::smoothstep(1.8, 4.0, rise) * (1.0 - glm::smoothstep(12.0, 23.0, rise));
    }
    return terraces(seed, p, h, std::max(coastal, 0.60 * bank));
}

}                                    
