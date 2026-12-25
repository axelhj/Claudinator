#pragma once

#include "gen/terrain_drape.hpp"
#include "scene.hpp"
#include "noise.hpp"
#include "terrain.hpp"
#include "watershed.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {

inline float riverMoisture(const terrain::RiverSample& sample, double ground) {
    const double distance = std::max(sample.signedBankDistance, 0.0);
    return float((1.0 - glm::smoothstep(3.0, 48.0, distance)) *
                 (1.0 - glm::smoothstep(0.8, 8.0, ground - sample.surface)));
}

inline float riverMoisture(const terrain::Watershed& water, glm::dvec2 p, double ground) {
    const auto sample = water.sample(p);
    return sample ? riverMoisture(*sample, ground) : 0.0f;
}

inline glm::vec3 riverbankTint(const terrain::Watershed& water, glm::dvec2 p, double ground) {
    const auto sample = water.sample(p);
    if (!sample) return glm::vec3(1.0f);
    const float moisture = riverMoisture(*sample, ground);
    const double edge = 19. + 11. * noise::gradient(0xD171, p / 31.);
    const float silt = float((1.0 - glm::smoothstep(2.0, edge, std::abs(sample->signedBankDistance))) *
                             (1.0 - glm::smoothstep(0.3, 2.3, std::abs(ground - sample->surface))));
    const float dry = float(glm::smoothstep(-.4, .45, noise::gradient(0x51A7, p / 76.)));
    const auto mud = glm::mix(glm::vec3(.81f, .43f, .36f), glm::vec3(1.46f, .89f, .72f), dry);
    const auto tint = glm::mix(glm::vec3(.70f, .90f, .79f), mud, silt);
    return glm::mix(glm::vec3(1.0f), tint, moisture);
}

namespace river {

struct Vertex {
    glm::dvec3 position;
    double depth;
};

inline std::size_t clip(const std::array<Vertex, 9>& in, std::size_t n, std::array<Vertex, 9>& out,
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

inline void addReach(std::vector<::Vertex>& out, const terrain::Watershed& water,
                     std::size_t i, glm::dvec2 origin, double size, bool fine, const TerrainSurface* ground) {
    const auto reaches = water.reaches();
    const auto& r = reaches[i];
    const auto end = origin + size;
    const auto d = r.to.position - r.from.position;
    if (glm::dot(d, d) < 1e-8) return;
    const double extent = 5.0 + 1.6 * std::max(r.from.halfWidth, r.to.halfWidth);
    const auto lo = glm::min(r.from.position, r.to.position) - extent;
    const auto hi = glm::max(r.from.position, r.to.position) + extent;
    if (glm::any(glm::greaterThanEqual(lo, end)) || glm::any(glm::lessThanEqual(hi, origin))) return;

    const auto direction = glm::normalize(d);
    const double length = glm::length(d);
    const auto section = [&](double t) {
        const auto centre = glm::mix(r.from.position, r.to.position, t);
        const auto offset = water.bankOffset(i, t);
        const double width = glm::dot(offset, glm::dvec2(-direction.y, direction.x));
        const double height = glm::mix(r.from.surface, r.to.surface, t);
        const double overlap = 1.0 + std::min(4.0, width * 0.35) / width;
        const auto vertex = [&](double across) {
            const auto p = centre + offset * across;
            const double depth = terrain::Watershed::channelDepth(r.kind, width, (std::abs(across) - 1.0) * width);
            const auto bed = water.sample(p);
            const double joinedDepth = bed && bed->id != r.id && std::abs(height - bed->surface) < 0.3 ?
                std::max(depth, height - bed->surface + bed->depth) : depth;
            return Vertex{{p.x, height, p.y}, joinedDepth};
        };
        // The small overlap lets the terrain's triangle planes meet the water at their own shoreline.
        return std::array{vertex(overlap), vertex(1.0), vertex(0.55), vertex(0.0), vertex(-0.55), vertex(-1.0), vertex(-overlap)};
    };
    const bool estuary = r.kind == terrain::Watercourse::River && r.to.surface < 1.15;
    const auto renderVertex = [&](const Vertex& v) -> ::Vertex {
        return {{float(v.position.x - origin.x), float(v.position.y), float(v.position.z - origin.y)},
                {float(direction.x * 0.125), 1.0f, float(direction.y * 0.125)},
                {float(v.depth), r.kind == terrain::Watercourse::Wetland ? 0.0f : 1.0f},
                {1.0f, 1.0f, 1.0f}, std::uint32_t(Material::LakeWater), estuary ? 1u : 0u};
    };
    const auto emit = [&](Vertex al, Vertex ar, Vertex bl, Vertex br) {
        std::array<Vertex, 9> face{al, ar, br, bl};
        std::array<Vertex, 9> scratch;
        auto n = clip(face, 4, scratch, 0, origin.x, 1.0);
        n = clip(scratch, n, face, 0, end.x, -1.0);
        n = clip(face, n, scratch, 2, origin.y, 1.0);
        n = clip(scratch, n, face, 2, end.y, -1.0);
        for (std::size_t k = 1; k + 1 < n; ++k) {
            const auto across = face[k + 1].position - face[0].position;
            const auto along = face[k].position - face[0].position;
            if (glm::cross(across, along).y <= 1e-8) continue;
            out.insert(out.end(), {renderVertex(face[0]), renderVertex(face[k + 1]), renderVertex(face[k])});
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
        if (ground && r.kind == terrain::Watercourse::River && !estuary) {
            // Coarse terrain can miss the channel. Keep the distant water continuous over its triangles.
            const auto local = [&](const Vertex& v) { return glm::dvec2(v.position.x, v.position.z) - origin; };
            drape::polygon(out, *ground, {local(from[1]), local(from[5]), local(to[5]), local(to[1])},
                           0.12, [&](glm::dvec2 p, double terrainHeight, glm::vec3) {
                p += origin;
                const double t = glm::clamp(glm::dot(p - r.from.position, direction) / length, 0.0, 1.0);
                const double level = glm::mix(r.from.surface, r.to.surface, t);
                const auto bed = water.sample(p);
                const double y = glm::mix(level, std::max(level, terrainHeight), glm::smoothstep(1.15, 2.5, level));
                return renderVertex({{p.x, y, p.y}, bed ? bed->depth : 0.0});
            });
        } else {
            for (std::size_t bank = 1; bank < from.size(); ++bank)
                emit(from[bank - 1], from[bank], to[bank - 1], to[bank]);
        }
        from = to;
    }
}

}                    

inline void addRiverSurface(std::vector<Vertex>& out, const terrain::Watershed& water, glm::dvec2 origin, double size,
                            bool fine = false, const TerrainSurface* ground = nullptr) {
    const auto reaches = water.reaches();
    if (size <= terrain::Watershed::kLookupPitch) {
        for (const auto i : water.reachesNear(origin + size * 0.5)) river::addReach(out, water, i, origin, size, fine, ground);
        return;
    }
    for (std::size_t i = 0; i < reaches.size(); ++i) river::addReach(out, water, i, origin, size, fine, ground);
}

}                  
