#pragma once
#include "gen/terrain_drape.hpp"
#include "plan.hpp"
#include <numbers>

namespace gen {
inline double pathRadius(double a) {
    return .616 + .063 * std::sin(3. * a + .46) + .038 * std::cos(5. * a);
}

// Work in the same park frame as the land mask. Using parametric positions
// shared across tiles keeps the path and its vegetation clearance continuous.
inline bool onTrail(const town::MetroPark* park, glm::dvec2 p, double room) {
    if (!park) return false;
    const auto d = p - park->centre;
    const glm::dvec2 side(-park->along.y, park->along.x);
    const auto q = glm::dvec2(glm::dot(d, park->along), glm::dot(d, side)) / park->radius;
    return std::abs(glm::length(q) - pathRadius(std::atan2(q.y, q.x))) * park->radius.y < room;
}

inline void addTrails(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
                      const TerrainSurface& surface) {
    const auto origin = grid::cellOrigin(cell);
    const auto* park = plan.metroPark(town::layoutAt(origin + grid::kCellSize * .5));
    if (!park) return;
    constexpr int steps = 400;
    const glm::dvec2 side(-park->along.y, park->along.x);
    const auto point = [&](int i) {
        const double a = 2. * std::numbers::pi * i / steps;
        return park->centre - origin + pathRadius(a) *
            (park->along * (std::cos(a) * park->radius.x) + side * (std::sin(a) * park->radius.y));
    };
    auto prev = point(-1), p = point(0), next = point(1);
    auto n = glm::normalize(next - prev);
    for (int i = 1; i <= steps; ++i) {
        const auto after = point(i + 1);
        const auto m = glm::normalize(after - p);
        const glm::dvec2 a(-1.65 * n.y, 1.65 * n.x), b(-1.65 * m.y, 1.65 * m.x);
        drape::polygon(out, surface, {p-a, next-b, next+b, p+a}, lod == 0 ? .032 : .09,
            [&](glm::dvec2 q, double y, glm::vec3 normal) {
                return Vertex{{float(q.x), float(y), float(q.y)}, normal, glm::vec2(q + origin),
                    {.79f,.67f,.46f}, std::uint32_t(Material::DirtTrack), 0};
            });
        p = next;
        next = after;
        n = m;
    }
}
} // namespace gen
