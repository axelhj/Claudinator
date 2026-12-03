#include "gen/metro_skyline.hpp"

#include "gen/terrain_drape.hpp"
#include "mesh.hpp"

#include <algorithm>

namespace gen {
namespace {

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
    if (length < 0.01) return;
    const glm::dvec2 along = (b - a) / length, across(-along.y, along.x);
    const glm::dvec2 side = across * (0.5 * width);
    const int steps = int(std::ceil(length / (surface.step * 2.0)));
    const glm::vec3 tone(highway ? 0.66f : 0.79f);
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

bool hasLayoutBuildings(const town::Plan& plan, glm::ivec2 cell) {
    if (const auto* district = plan.metro().tile(cell))
        return district->use != town::District::Docks && district->use != town::District::Airport;
    return town::settlementDistrict(plan, cell) != town::District::Rural;
}

void addFarRoads(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin,
                 double size, int quads, bool smallTile) {
    const FarSurface surface{out, quads, size / quads};
    const auto& net = plan.roads();
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        const town::Road& road = net.roads[i];
        if (!smallTile && road.kind == town::RoadKind::Street) continue;
        const bool major = road.kind == town::RoadKind::Highway || road.kind == town::RoadKind::Ring;
        const double width = std::max(road.width, surface.step * (major ? .21 : .12));
        if (!net.near(i, origin + 0.5 * size, 0.5 * size + width)) continue;
        for (std::size_t k = 1; k < road.pts.size(); ++k)
            roadRibbon(out, surface, road.pts[k - 1] - origin, road.pts[k] - origin, width, major);
    }
    const auto& metro = plan.metro();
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
        const double width = std::max(highway ? town::kHighwayWidth : 15.0, surface.step * (highway ? .28 : .13));
        roadRibbon(out, surface, road.a - origin, road.b - origin, width, highway);
    }
    if (!smallTile) return;
    if (hasLayoutBuildings(plan, town::layoutAt(origin))) {
        const auto layout = plan.layout(town::layoutAt(origin));
        if (layout)
            for (const auto& road : layout->roads) {
                if (road.kind == town::RoadKind::Highway || road.kind == town::RoadKind::Arterial) continue;
                for (std::size_t k = 1; k < road.pts.size(); ++k)
                    roadRibbon(out, surface, road.pts[k - 1] - origin, road.pts[k] - origin, road.width, false);
            }
    }
}

}  // namespace gen
