#include "fields.hpp"

#include "rng.hpp"
#include "terrain.hpp"

#include <array>
#include <limits>

namespace town {
namespace {

Farm followContour(const terrain::Island& land, Farm f) {
    constexpr double reach = 40.0;
    const glm::dvec2 x(reach, 0), z(0, reach);
    const glm::dvec2 slope(land.ground(f.site + x) - land.ground(f.site - x),
                           land.ground(f.site + z) - land.ground(f.site - z));
    const double steepness = glm::length(slope) / (2.0 * reach);
    f.curvature = glm::mix(0.055, 0.022, glm::smoothstep(0.0, 0.16, steepness));
    if (steepness <= 0.016) return f;
    f.contour = steepness > 0.035;
    auto contour = glm::normalize(glm::dvec2(-slope.y, slope.x));
    if (glm::dot(contour, f.u) < 0.0) contour = -contour;
    f.u = glm::normalize(glm::mix(f.u, contour, glm::smoothstep(0.016, 0.085, steepness)));
    f.v = {-f.u.y, f.u.x};
    f.field.y *= glm::mix(1.0, 0.73, glm::smoothstep(0.05, 0.19, steepness));
    return f;
}

}              

Farm farm(std::uint64_t seed, int i, int j) {
    Rng r(rng::hash(seed, 0xFA2E, i, j));
    Farm f;
    f.i = i, f.j = j;
    const double jx = r.uniform(0.2f, 0.8f), jz = r.uniform(0.2f, 0.8f);
    f.site = (glm::dvec2(i, j) + glm::dvec2(jx, jz)) * kFarmPitch;
    const double a = double(r.below(6)) * 3.14159265358979323846 / 12.0;
    f.u = {std::cos(a), std::sin(a)};
    f.v = {-f.u.y, f.u.x};
    f.field = {r.uniform(100.0f, 160.0f), r.uniform(80.0f, 130.0f)};
    f.stone = r.chance(0.35f);
    f.seed = r.next();
    return f;
}

Farm farmAt(std::uint64_t seed, glm::dvec2 p) {
    const int ci = int(std::floor(p.x / kFarmPitch)), cj = int(std::floor(p.y / kFarmPitch));
    Farm best;
    double bestD = std::numeric_limits<double>::max();
    for (int j = cj - 1; j <= cj + 1; ++j)
        for (int i = ci - 1; i <= ci + 1; ++i) {
            const Farm f = farm(seed, i, j);
            const auto delta = p - f.site;
            const double d = glm::dot(delta, delta);
            if (d < bestD) bestD = d, best = f;
        }
    return best;
}

Farm farm(const terrain::Island& land, int i, int j) {
    return followContour(land, farm(land.seed(), i, j));
}

Farm farmAt(const terrain::Island& land, glm::dvec2 p) {
    return followContour(land, farmAt(land.seed(), p));
}

Crop cropOf(const Farm& f, glm::ivec2 field) {
    if (field == glm::ivec2(0)) return Crop::Pasture;                 
    Rng r(rng::hash(f.seed, field.x, field.y));
    constexpr std::array<Crop, 6> kCrops{Crop::Pasture, Crop::Wheat, Crop::Wheat,
                                         Crop::Ploughed, Crop::Hay, Crop::Greens};
    return r.pick(kCrops);
}

glm::vec3 cropColour(Crop c) {
    switch (c) {
        case Crop::Wheat: return {0.3f, 0.22f, 0.08f};
        case Crop::Ploughed: return {0.1f, 0.07f, 0.045f};
        case Crop::Hay: return {0.2f, 0.19f, 0.08f};
        case Crop::Greens: return {0.07f, 0.13f, 0.03f};
        case Crop::Pasture: break;
    }
    return {0.25f, 0.35f, 0.15f};
}

}                   
