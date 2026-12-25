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
        if (da == 0.0 || db == 0.0 || (da < 0.0) == (db < 0.0)) continue;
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

inline void addReach(std::vector<::Vertex>& out, const terrain::Watershed& water,
                     std::size_t i, glm::dvec2 origin, double size, bool fine) {
    const auto reaches = water.reaches();
    const auto& r = reaches[i];
    const auto end = origin + size;
    const auto d = r.to.position - r.from.position;
    if (glm::dot(d, d) < 1e-8) return;
    const double extent = 5.0 + 1.6 * std::max(r.from.halfWidth, r.to.halfWidth);
    const auto lo = glm::min(r.from.position, r.to.position) - extent;
    const auto hi = glm::max(r.from.position, r.to.position) + extent;
    if (glm::any(glm::greaterThanEqual(lo, end)) || glm::any(glm::lessThanEqual(hi, origin))) return;

    const auto incoming = [&](glm::dvec2 at) {
        for (const auto j : water.reachesNear(at)) {
            const auto& other = reaches[j];
            if (other.kind == r.kind && other.to.position == at) return other.to.position - other.from.position;
        }
        return glm::dvec2(0.0);
    };
    auto before = incoming(r.from.position);
    if (before == glm::dvec2(0.0)) before = d;
    auto after = d;
    if (incoming(r.to.position) == d)
        for (const auto j : water.reachesNear(r.to.position)) {
            const auto& other = reaches[j];
            if (other.kind != r.kind || other.from.position != r.to.position) continue;
            after = other.to.position - other.from.position;
            break;
        }
    const auto fromOffset = bankOffset(before, d, r.from.halfWidth);
    const auto toOffset = bankOffset(d, after, r.to.halfWidth);
    const auto vertex = [](glm::dvec2 p, double height, double depth) {
        return Vertex{{p.x, height, p.y}, depth};
    };
                                                                                
    const auto direction = glm::normalize(d);
    const double length = glm::length(d);
    const auto side = sideOf(d);
    const double lead = glm::dot(glm::normalize(before), side);
    const double trail = glm::dot(glm::normalize(after), side);
    const auto section = [&](double t) {
        const auto centre = glm::mix(r.from.position, r.to.position, t);
        const double width = glm::mix(r.from.halfWidth, r.to.halfWidth, t);
        const auto offset = glm::mix(fromOffset, toOffset, t);
        const double curve = std::clamp(length * ((1.0 - t) * lead - t * trail), -9.0, 9.0) * t * (1.0 - t);
        const double height = glm::mix(r.from.surface, r.to.surface, t);
        const double depth = (r.kind == terrain::Watercourse::Wetland ? 0.3 : 0.7) * (0.65 + 0.045 * width);
        const auto bank = [&](double sign) {
            const auto p = centre + sign * offset;
            const double undulation = std::sin(0.083 * p.x + 0.037 * p.y) + 0.54 * std::sin(0.041 * p.x - 0.13 * p.y);
            return vertex(p + side * (curve + t * (1.0 - t) * std::min(3.0, 0.28 * width) * undulation), height, depth * 0.18);
        };
        const auto left = bank(1.0), right = bank(-1.0);
        return std::array<Vertex, 3>{left, {(left.position + right.position) * 0.5, depth}, right};
    };
    const auto emit = [&](Vertex al, Vertex ar, Vertex bl, Vertex br) {
        std::array<Vertex, 8> face{al, ar, br, bl};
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
    const int steps = std::max(1, int(std::ceil(length / 6.0)));
    auto from = section(0.0);
    for (int k = 1; k <= steps; ++k) {
        const auto to = section(double(k) / steps);
        // Keep the canonical fine polyline where a strip can intersect a tile boundary.
        // Interior coarse chords span at most four fine intervals.
        const auto centre = glm::mix(r.from.position, r.to.position, double(k) / steps);
        const auto margin = glm::min(centre - origin, end - centre);
        const auto cell = centre / grid::kCellSize;
        const auto cellMargin = glm::abs(cell - glm::round(cell)) * grid::kCellSize;
        if (!fine && k != steps && k % 4 && glm::min(margin, cellMargin).x > extent + 24.0 &&
            glm::min(margin, cellMargin).y > extent + 24.0) continue;
        emit(from[0], from[1], to[0], to[1]);
        emit(from[1], from[2], to[1], to[2]);
        from = to;
    }
}

}                    

inline void addRiverSurface(std::vector<Vertex>& out, const terrain::Watershed& water, glm::dvec2 origin, double size, bool fine = false) {
    const auto reaches = water.reaches();
    if (size <= terrain::Watershed::kLookupPitch) {
        for (const auto i : water.reachesNear(origin + size * 0.5)) river::addReach(out, water, i, origin, size, fine);
        return;
    }
    for (std::size_t i = 0; i < reaches.size(); ++i) river::addReach(out, water, i, origin, size, fine);
}

}                  
