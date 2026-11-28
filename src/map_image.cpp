#include "map_image.hpp"

#include "terrain.hpp"

#include <algorithm>
#include <cmath>

namespace town {

glm::dvec2 mapPixel(glm::dvec2 p, int size) { return (p + grid::kWorldHalf) * (size / (2.0 * grid::kWorldHalf)); }
glm::dvec2 mapWorld(glm::dvec2 px, int size) { return px * (2.0 * grid::kWorldHalf / size) - grid::kWorldHalf; }

std::vector<std::uint8_t> mapImage(const Plan& plan, int size) {
    const std::vector<std::uint8_t> rgb = terrain::debugMap(plan.island(), size, false);
    std::vector<std::uint8_t> out(std::size_t(size) * std::size_t(size) * 4);
    for (std::size_t i = 0; i < std::size_t(size) * std::size_t(size); ++i) {
        for (int k = 0; k < 3; ++k) out[i * 4 + std::size_t(k)] = std::uint8_t(rgb[i * 3 + std::size_t(k)] * 0.85);
        out[i * 4 + 3] = 255;
    }
    const auto blend = [&](int x, int y, glm::dvec3 c, double a) {
        if (x < 0 || y < 0 || x >= size || y >= size) return;
        std::uint8_t* v = &out[(std::size_t(y) * std::size_t(size) + std::size_t(x)) * 4];
        for (int k = 0; k < 3; ++k) v[k] = std::uint8_t(std::clamp(glm::mix(v[k] / 255.0, c[k], a), 0.0, 1.0) * 255.0 + 0.5);
    };
    // Plots: light blocks (a square paler still).
    for (const Plot& p : plan.plots()) {
        glm::dvec2 lo(1e18), hi(-1e18);
        for (int k = 0; k < 4; ++k) lo = glm::min(lo, mapPixel(p.corner(k), size)), hi = glm::max(hi, mapPixel(p.corner(k), size));
        for (int y = int(std::floor(lo.y)); y <= int(std::ceil(hi.y)); ++y)
            for (int x = int(std::floor(lo.x)); x <= int(std::ceil(hi.x)); ++x) {
                const glm::dvec2 d = mapWorld({x + 0.5, y + 0.5}, size) - p.centre;
                if (std::abs(glm::dot(d, p.right())) > p.size.x * 0.5 || std::abs(glm::dot(d, p.front)) > p.size.y * 0.5) continue;
                blend(x, y, p.square ? glm::dvec3(0.9, 0.88, 0.82) : glm::dvec3(0.74, 0.72, 0.68), 0.75);
            }
    }
    // Roads: a disc stamped every half pixel along each segment, wider for higher ranks.
    const double texel = 2.0 * grid::kWorldHalf / size;
    const auto stroke = [&](glm::dvec2 a, glm::dvec2 b, double radius, const auto& colourAt) {
        const double len = glm::length(b - a);
        const int r = int(std::ceil(radius));
        for (double t = 0.0; t <= len; t += texel * 0.5) {
            const glm::dvec2 w = a + (b - a) * (len > 0.0 ? t / len : 0.0), q = mapPixel(w, size);
            const glm::dvec3 c = colourAt(w);
            for (int dy = -r; dy <= r; ++dy)
                for (int dx = -r; dx <= r; ++dx) {
                    const glm::ivec2 k(glm::floor(q) + glm::dvec2(dx, dy));
                    if (glm::length(glm::dvec2(k) + 0.5 - q) <= radius + 0.5) blend(k.x, k.y, c, 1.0);
                }
        }
    };
    for (int rank = 0; rank < 3; ++rank)  // streets under main roads under the highway
        for (const Road& road : plan.roads().roads) {
            const bool highway = road.kind == RoadKind::Highway;
            const bool street = road.kind == RoadKind::Street || road.kind == RoadKind::Collector;
            if ((highway ? 2 : street ? 0 : 1) != rank) continue;
            const Viaduct* deck = nullptr;
            for (const Viaduct& v : plan.roads().viaducts)
                if (&plan.roads().roads[v.road] == &road) deck = &v;
            const double radius = std::max(0.5, road.width * 0.5 / texel) + (highway ? 1.0 : street ? 0.0 : 0.5);
            for (std::size_t i = 1; i < road.pts.size(); ++i)
                stroke(road.pts[i - 1], road.pts[i], radius, [&](glm::dvec2 w) {
                    if (highway) return deck && deck->over(arcLength(road, w)) ? glm::dvec3(1.0, 0.78, 0.25) : glm::dvec3(0.95, 0.5, 0.08);
                    return street ? glm::dvec3(0.86, 0.85, 0.82) : glm::dvec3(0.98);
                });
        }
    return out;
}

}  // namespace town
