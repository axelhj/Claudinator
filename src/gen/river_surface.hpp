#pragma once

#include "scene.hpp"
#include "terrain.hpp"
#include "watershed.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {

inline float riverMoisture(const terrain::Watershed& water, glm::dvec2 p, double ground) {
    const auto sample = water.sample(p);
    if (!sample) return 0.0f;
    const double distance = std::max(sample->signedBankDistance, 0.0);
    return float((1.0 - glm::smoothstep(3.0, 48.0, distance)) *
                 (1.0 - glm::smoothstep(0.8, 8.0, ground - sample->surface)));
}

inline glm::vec3 riverbankTint(const terrain::Watershed& water, glm::dvec2 p, double ground) {
    const float moisture = riverMoisture(water, p, ground);
    return glm::mix(glm::vec3(1.0f), glm::vec3(0.70f, 0.90f, 0.79f), moisture);
}

namespace river {

struct Vertex {
    glm::dvec3 position;
    double depth;
};

inline std::size_t clip(const std::array<Vertex, 8>& in, std::size_t n, std::array<Vertex, 8>& out,
                        unsigned axis, double edge, double side) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const auto a = in[i], b = in[(i + 1) % n];
        const double da = side * (a.position[axis] - edge), db = side * (b.position[axis] - edge);
        if (da >= 0.0) out[count++] = a;
        if ((da < 0.0) == (db < 0.0)) continue;
        const double t = da / (da - db);
        out[count] = {glm::mix(a.position, b.position, t), glm::mix(a.depth, b.depth, t)};
        out[count++].position[axis] = edge;
    }
    return count;
}

inline glm::dvec2 sideOf(glm::dvec2 direction) {
    return glm::normalize(glm::dvec2(-direction.y, direction.x));
}

                                                                         
inline glm::dvec2 bankOffset(glm::dvec2 incoming, glm::dvec2 outgoing, double width) {
    const auto normal = sideOf(incoming), sum = normal + sideOf(outgoing);
    const auto bisector = glm::dot(sum, sum) > 0.001 ? glm::normalize(sum) : normal;
    return bisector * (width / std::max(0.65, glm::dot(normal, bisector)));
}

inline void addReach(std::vector<::Vertex>& out, std::span<const terrain::RiverReach> reaches,
                     std::size_t i, glm::dvec2 origin, double size) {
    const auto& r = reaches[i];
    const auto end = origin + size;
    const auto d = r.to.position - r.from.position;
    const double extent = 1.6 * std::max(r.from.halfWidth, r.to.halfWidth);
    const auto lo = glm::min(r.from.position, r.to.position) - extent;
    const auto hi = glm::max(r.from.position, r.to.position) + extent;
    if (glm::any(glm::greaterThanEqual(lo, end)) || glm::any(glm::lessThanEqual(hi, origin))) return;

    const glm::dvec2 before = i > 0 && reaches[i - 1].to.position == r.from.position
        ? r.from.position - reaches[i - 1].from.position : d;
    const glm::dvec2 after = i + 1 < reaches.size() && reaches[i + 1].from.position == r.to.position
        ? reaches[i + 1].to.position - r.to.position : d;
    const auto fromOffset = bankOffset(before, d, r.from.halfWidth);
    const auto toOffset = bankOffset(d, after, r.to.halfWidth);
    const auto vertex = [](glm::dvec2 p, double height, double depth) {
        return Vertex{{p.x, height, p.y}, depth};
    };
                                                                                
    const auto direction = glm::normalize(d);
    const auto emit = [&](glm::dvec2 a, glm::dvec2 b, double depthFactor) {
        const double da = depthFactor * (0.65 + 0.045 * r.from.halfWidth);
        const double db = depthFactor * (0.65 + 0.045 * r.to.halfWidth);
        std::array<Vertex, 8> face{
            vertex(r.from.position + a, r.from.surface, da),
            vertex(r.from.position - a, r.from.surface, da),
            vertex(r.to.position - b, r.to.surface, db),
            vertex(r.to.position + b, r.to.surface, db),
        };
        std::array<Vertex, 8> scratch;
        auto n = clip(face, 4, scratch, 0, origin.x, 1.0);
        n = clip(scratch, n, face, 0, end.x, -1.0);
        n = clip(face, n, scratch, 2, origin.y, 1.0);
        n = clip(scratch, n, face, 2, end.y, -1.0);
        const auto append = [&](const Vertex& v) {
            out.push_back({{float(v.position.x - origin.x), float(v.position.y), float(v.position.z - origin.y)},
                           {float(direction.x * 0.125), 1.0f, float(direction.y * 0.125)},
                           {float(v.depth), r.kind == terrain::Watercourse::Wetland ? 0.0f : 1.0f},
                           {1.0f, 1.0f, 1.0f},
                           std::uint32_t(Material::LakeWater), 0});
        };
        for (std::size_t k = 1; k + 1 < n; ++k) {
            const auto across = face[k + 1].position - face[0].position;
            const auto along = face[k].position - face[0].position;
            if (glm::cross(across, along).y <= 1e-8) continue;
            append(face[0]);
            append(face[k + 1]);
            append(face[k]);
        }
    };
    emit(fromOffset, toOffset, r.kind == terrain::Watercourse::Wetland ? 0.3 : 0.7);
}

}                    

inline void addRiverSurface(std::vector<Vertex>& out, const terrain::Watershed& water, glm::dvec2 origin, double size) {
    const auto reaches = water.reaches();
    if (size <= terrain::Watershed::kLookupPitch) {
        for (const auto i : water.reachesNear(origin + size * 0.5)) river::addReach(out, reaches, i, origin, size);
        return;
    }
    for (std::size_t i = 0; i < reaches.size(); ++i) river::addReach(out, reaches, i, origin, size);
}

}                  
