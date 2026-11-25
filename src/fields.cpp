#include "fields.hpp"

#include "rng.hpp"

#include <array>
#include <limits>

namespace town {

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
            const double d = glm::length(p - f.site);
            if (d < bestD) bestD = d, best = f;
        }
    return best;
}

Crop cropOf(const Farm& f, glm::ivec2 field) {
    if (field == glm::ivec2(0)) return Crop::Pasture;  // the farmyard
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

}  // namespace town
