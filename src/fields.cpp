#include "fields.hpp"

#include "noise.hpp"
#include "rng.hpp"
#include "terrain.hpp"

#include <array>
#include <limits>

namespace town {
namespace {

glm::dvec2 farmSite(int i, int j, Rng& r) {
    const double jx = r.uniform(0.2f, 0.8f), jz = r.uniform(0.2f, 0.8f);
    return (glm::dvec2(i, j) + glm::dvec2(jx, jz)) * kFarmPitch;
}

Farm followContour(const terrain::Island& land, Farm f) {
    constexpr double reach = 40.0;
    const glm::dvec2 x(reach, 0), z(0, reach);
    const glm::dvec2 slope(land.ground(f.site + x) - land.ground(f.site - x),
                           land.ground(f.site + z) - land.ground(f.site - z));
    const double steepness = glm::length(slope) / (2.0 * reach);
    f.curvature = 0.;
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
    f.site = farmSite(i,j,r);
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
    glm::ivec2 best(ci,cj);
    double bestD = std::numeric_limits<double>::max();
    for (int j = cj - 1; j <= cj + 1; ++j)
        for (int i = ci - 1; i <= ci + 1; ++i) {
            Rng r(rng::hash(seed, 0xFA2E, i, j));
            const auto delta = p - farmSite(i,j,r);
            const double d = glm::dot(delta, delta);
            if (d < bestD) bestD = d, best = {i,j};
        }
    return farm(seed,best.x,best.y);
}

Farm farm(const terrain::Island& land, int i, int j) {
    return followContour(land, farm(land.seed(), i, j));
}

Farm farmAt(const terrain::Island& land, glm::dvec2 p) {
    return followContour(land, farmAt(land.seed(), p));
}

// Anisotropic Voronoi sites in contour coordinates. Keep a surveyed square
// near each small farmyard by aligning its site and eight neighbours.
glm::dvec2 Farm::nucleus(glm::ivec2 id) const {
    const auto centre = glm::dvec2(id)+.5;
    if (id == glm::ivec2(0)) return centre;
    if (std::max(field.x,field.y) < 75.) {
        const glm::ivec2 surveyed((seed & 1) ? 1 : -1, (seed & 2) ? 1 : -1);
        if (glm::all(glm::lessThanEqual(glm::abs(id - surveyed), glm::ivec2(1)))) return centre;
    }
    Rng r(rng::hash(seed,id.x,id.y,0xF13D));
    const double x = r.uniform(-.305f,.305f);
    return centre+glm::dvec2(x,r.uniform(-.305f,.305f));
}

glm::ivec2 Farm::fieldOf(glm::dvec2 p) const {
    auto q = local(p);
    const glm::ivec2 cell(glm::floor(q));
    glm::ivec2 owner = cell;
    double best = 1e9;
    for (int j=-1; j<=1; ++j) for (int i=-1; i<=1; ++i) {
        const auto id = cell+glm::ivec2(i,j);
        const auto d = q-nucleus(id);
        const double cost = glm::dot(d,d);
        if (cost < best) best = cost, owner = id;
    }
    return owner;
}

std::vector<glm::dvec2> Farm::parcel(glm::ivec2 id) const {
    const auto siteUV = nucleus(id);
    const auto centre = pos(siteUV.x,siteUV.y);
    const bool small = std::max(field.x,field.y)<75.;
    std::vector<glm::dvec2> poly{{-1,-1},{1,-1},{1,1},{-1,1}};
    std::vector<glm::dvec2> clipped;
    for (int j=-2; j<=2; ++j) for (int i=-2; i<=2; ++i) {
        if (!i && !j) continue;
        const auto d = nucleus(id+glm::ivec2(i,j))-siteUV;
        const double limit = .5*glm::dot(d,d)-2.4*glm::length(d/field);
        clipped.clear();
        for (std::size_t k=0; k<poly.size(); ++k) {
            const auto a=poly[k], b=poly[(k+1)%poly.size()];
            const double ha=limit-glm::dot(a,d), hb=limit-glm::dot(b,d);
            if (ha>0) clipped.push_back(a);
            if ((ha>0)!=(hb>0)) clipped.push_back(a+(b-a)*(ha/(ha-hb)));
        }
        poly.swap(clipped);
    }
    Rng r(rng::hash(seed,id.x,id.y,0xC075));
    std::vector<glm::dvec2> rim;
    for (std::size_t i=0; i<poly.size(); ++i) {
        const auto a=poly[i], b=poly[(i+1)%poly.size()];
        const double length = glm::length((a-b)*field);
        const int steps = small ? 1 : std::clamp(int(std::ceil(length/42.)),1,10);
        const double bite = r.chance(.42f) ? r.uniform(.21f,.54f) : r.uniform(.02f,.14f);
        for (int j=0; j<steps; ++j) {
            const double t=double(j)/steps;
            const double inward = j ? bite*std::pow(std::sin(t*3.14159265), 2.) : 0.;
            const auto uv = siteUV + glm::mix(a,b,t)*(1.-inward);
            rim.push_back(centre+(uv.x-siteUV.x)*field.x*u+(uv.y-siteUV.y)*field.y*v);
        }
    }
    return rim;
}

bool insideParcel(const std::vector<glm::dvec2>& rim, glm::dvec2 p) {
    bool odd = false;
    for (std::size_t i=0; i<rim.size(); ++i) {
        const auto a=rim[i], b=rim[(i+1)%rim.size()];
        if ((a.y>p.y)!=(b.y>p.y) && p.x < a.x+(b.x-a.x)*(p.y-a.y)/(b.y-a.y)) odd=!odd;
    }
    return odd;
}

bool Farm::contains(glm::ivec2 id, glm::dvec2 p) const {
    return insideParcel(parcel(id),p);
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
        case Crop::Wheat: return {.43f,.279f,.052f};
        case Crop::Ploughed: return {.168f,.083f,.043f};
        case Crop::Hay: return {0.2f, 0.19f, 0.08f};
        case Crop::Greens: return {.056f,.172f,.024f};
        case Crop::Pasture: break;
    }
    return {0.25f, 0.35f, 0.15f};
}

}                   
