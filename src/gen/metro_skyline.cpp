#include "gen/metro_skyline.hpp"

#include "gen/terrain_drape.hpp"
#include "mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>

namespace gen {
namespace {

struct SkyType {
    int blocks;
    float heightMin, heightMax, halfMin, halfMax;
};

SkyType skylineOf(town::District d) {
    switch (d) {
        case town::District::Downtown: return {180, 22, 91, 9, 20};
        case town::District::Midtown: return {110, 12, 61, 9, 23};
        case town::District::Commercial: return {32, 7, 27, 11, 26};
        case town::District::InnerResidential: return {145, 15, 72, 8, 17};
        case town::District::Suburb: return {36, 4, 9, 5, 12};
        case town::District::Upscale: return {18, 4, 12, 6, 12};
        case town::District::Industrial: return {30, 7, 16, 15, 40};
        case town::District::Docks: return {12, 6, 14, 14, 34};
        default: return {};
    }
}

struct FarSurface {
    const std::vector<Vertex>& vertices;
    int n;
    double step;

    const Vertex& point(int x, int z) const {
        const int i = std::min(x, n - 1), j = std::min(z, n - 1);
        // Top triangles of the quad are a,d,b and b,d,c (see addTerrainPatch).
        const int corner = x == i ? (z == j ? 0 : 1) : (z == j ? 2 : 5);
        return vertices[std::size_t(6 * (j * n + i) + corner)];
    }
    double H(int x, int z) const { return point(x, z).pos.y; }
    glm::vec3 normal(int x, int z) const { return point(x, z).normal; }
};

void roadRibbon(std::vector<Vertex>& out, const FarSurface& surface, glm::dvec2 a, glm::dvec2 b,
                double width, bool highway) {
    const double limit = surface.step * surface.n;
    if (!town::cropLine(a, b, glm::dvec2(-width), glm::dvec2(limit + width))) return;
    const double length = glm::distance(a, b);
    const glm::dvec2 along = (b - a) / length, across(-along.y, along.x);
    const glm::dvec2 side = across * (0.5 * width);
    const int steps = int(std::ceil(length / (surface.step * 2.0)));
    const glm::vec3 tone(highway ? 0.9f : 0.68f);
    for (int k = 0; k < steps; ++k) {
        const glm::dvec2 p = glm::mix(a, b, double(k) / steps);
        const glm::dvec2 q = glm::mix(a, b, double(k + 1) / steps);
        drape::polygon(out, surface, {p - side, p + side, q + side, q - side},
                       highway ? 0.45 : 0.3, [&](glm::dvec2 at, double y, glm::vec3 normal) {
            return Vertex{{float(at.x), float(y), float(at.y)}, normal,
                          {float(glm::dot(at - a, across)), float(glm::dot(at - a, along))},
                          tone, std::uint32_t(Material::Asphalt), 0};
        });
    }
}

}  // namespace

void addFarRoads(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin,
                 double size, int quads, bool smallTile) {
    const FarSurface surface{out, quads, size / quads};
    if (smallTile) {
        const auto& net = plan.roads();
        for (std::size_t i = 0; i < net.roads.size(); ++i) {
            const town::Road& road = net.roads[i];
            if (!net.near(i, origin + 0.5 * size, 0.5 * size + road.width)) continue;
            const bool highway = road.kind == town::RoadKind::Highway;
            for (std::size_t k = 1; k < road.pts.size(); ++k)
                roadRibbon(out, surface, road.pts[k - 1] - origin, road.pts[k] - origin, road.width, highway);
        }
    }
    const auto& metro = plan.metro();
    if (metro.roads().empty()) return;
    const auto lo = town::layoutAt(origin - town::kHighwayWidth);
    const auto hi = town::layoutAt(origin + size + town::kHighwayWidth);
    std::vector<std::size_t> roads;
    for (int z = lo.y; z <= hi.y; ++z)
        for (int x = lo.x; x <= hi.x; ++x) {
            const auto& ids = metro.roadsIn({x, z});
            roads.insert(roads.end(), ids.begin(), ids.end());
        }
    std::sort(roads.begin(), roads.end());
    roads.erase(std::unique(roads.begin(), roads.end()), roads.end());
    for (std::size_t id : roads) {
        const auto& road = metro.roads()[id];
        const bool highway = road.kind != town::MetroRoadKind::Arterial;
        roadRibbon(out, surface, road.a - origin, road.b - origin, highway ? town::kHighwayWidth : 15.0, highway);
    }
}

void addMetroSkyline(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin, double size) {
    const auto& metro = plan.metro();
    if (metro.metros().empty()) return;
    const auto lo = town::layoutAt(origin);
    const auto hi = town::layoutAt(origin + size - 0.01);
    MeshBuilder mesh(out);
    for (int z = lo.y; z <= hi.y; ++z)
        for (int x = lo.x; x <= hi.x; ++x) {
            const auto* tile = metro.tile({x, z});
            if (!tile) continue;
            const auto shape = skylineOf(tile->use);
            const auto& roads = metro.roadsIn({x, z});
            Rng r(rng::hash(plan.seed(), 0x54B014, x, z));
            const glm::dvec2 tileOrigin = glm::dvec2(x, z) * town::kLayoutSize;
            // Group distant blocks into neighbourhood silhouettes with green space between them.
            constexpr int side = 4;
            constexpr double pitch = town::kLayoutSize / side;
            std::array<glm::dvec2, side * side> centres;
            for (int j = 0; j < int(centres.size()); ++j) {
                const double sx = r.uniform(0.34f, 0.66f), sz = r.uniform(0.34f, 0.66f);
                centres[j] = tileOrigin + glm::dvec2(j % side + sx, j / side + sz) * pitch;
            }
            for (int i = 0; i < shape.blocks; ++i) {
                const double px = r.uniform(-140.0f, 140.0f), pz = r.uniform(-140.0f, 140.0f);
                const glm::dvec2 p = centres[i % centres.size()] + glm::dvec2(px, pz);
                const float h = r.uniform(shape.heightMin, shape.heightMax), w = r.uniform(shape.halfMin, shape.halfMax);
                const float tint = r.uniform(0.42f, 0.7f);
                if (p.x < origin.x || p.x >= origin.x + size || p.y < origin.y || p.y >= origin.y + size ||
                    plan.island().shore(p) < 120.0 || town::hoodAt(plan.island(), plan.hoods(), p).hood >= 0 ||
                    town::slopeAt(plan.island(), p) > 0.12) continue;
                if (std::any_of(roads.begin(), roads.end(), [&](std::size_t id) {
                    const auto& road = metro.roads()[id];
                    return town::segmentDistance(p, road.a, road.b) < 13.0 + 1.25 * w;
                })) continue;
                mesh.surface = {i % 3 == 0 ? Material::Brick : Material::Concrete, glm::vec3(tint)};
                const float ground = float(plan.island().ground(p));
                mesh.box({float(p.x - origin.x), ground + h * 0.5f - 0.5f, float(p.y - origin.y)}, {w, h * 0.5f + 0.5f, w * 0.8f});
            }
        }
}

}  // namespace gen
