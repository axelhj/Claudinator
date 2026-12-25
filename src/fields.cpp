#include "fields.hpp"

#include "noise.hpp"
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
    f.field *= glm::mix(1.0, 0.55, glm::smoothstep(0.035, 0.24, steepness));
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
    const double scale = glm::smoothstep(-.40, .40, noise::fbm(seed + 0xFA2E, f.site / 3300.0, 2));
    f.field = glm::mix(glm::dvec2(60, 46), glm::dvec2(235, 182), scale)
        * glm::dvec2(r.uniform(.83f, 1.15f), r.uniform(.81f, 1.16f));
    // Give neighbouring farms a regional bias, while mixing holdings within each belt.
    Rng holding(rng::hash(seed,0xF13D,i,j));
    const double kind = holding.uniform()*.76 + scale*.24;
    if (kind < .245) {
        const double side = holding.uniform(35.f,69.f);
        f.field = {side,side*holding.uniform(.94f,1.06f)};
    } else if (kind > .71) {
        // Long contour strips leave room for the farmyard and access lane in the central row.
        f.field = {holding.uniform(265.f,kind > .89 ? 520.f : 395.f),holding.uniform(85.f,172.f)};
    } else if (holding.chance(.32f)) {
        f.field = {holding.uniform(75.f,120.f),holding.uniform(125.f,215.f)};
    }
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

std::vector<glm::dvec2> Farm::parcel(glm::ivec2 id) const {
    Rng cuts(rng::hash(seed, id.x, id.y, 0xC075));
    const auto anchor = glm::dvec2(id);
    const auto margin = glm::dvec2(2.5) / field;
    const auto lo = anchor + margin, hi = anchor + 1.0 - margin;
    const glm::dvec2 corners[] = {{lo.x, lo.y}, {hi.x, lo.y}, {hi.x, hi.y}, {lo.x, hi.y}};
    // Bevel in world space so curved row axes still produce convex parcels for the terrain draper.
    glm::dvec2 rim[4];
    for (int i = 0; i < 4; ++i) rim[i] = pos(corners[i].x, corners[i].y);
    const int first = int(cuts.below(4));
    const bool small = std::max(field.x,field.y) < 75.;
    const float bevel = small ? .035f : cuts.uniform(.21f,.47f);
    std::vector<glm::dvec2> polygon;
    polygon.reserve(8);
    for (int corner = 0; corner < 4; ++corner) {
        const auto p = rim[corner];
        if (corner == first || (!small && cuts.chance(.62f))) {
            polygon.push_back(glm::mix(p, rim[(corner + 3) % 4], double(cuts.uniform(.022f,bevel))));
            polygon.push_back(glm::mix(p, rim[(corner + 1) % 4], double(cuts.uniform(.022f,bevel))));
        } else {
            polygon.push_back(p);
        }
    }
    return polygon;
}

bool Farm::contains(glm::ivec2 id, glm::dvec2 p) const {
    const auto polygon = parcel(id);
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const auto edge = polygon[(i + 1) % polygon.size()] - polygon[i], off = p - polygon[i];
        if (edge.x * off.y < edge.y * off.x) return false;
    }
    return true;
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
