#include "gen/metro_skyline.hpp"

#include "gen/terrain_drape.hpp"
#include "gen/road_parts.hpp"
#include "mesh.hpp"

#include <algorithm>

namespace gen {
namespace {

std::uint32_t roadPaint(town::RoadKind kind, double width, bool exterior) {
    constexpr std::uint32_t highway = 1u, ring = 2u, centre = 4u;
    if (kind == town::RoadKind::Highway) return highway;
    const auto stripe = kind == town::RoadKind::Ring ? ring : width >= 11.0 ? centre : 0u;
    const auto edge = exterior ? std::uint32_t(std::lround((width * 0.5 - 0.4) * 100.0)) : 0u;
    return stripe | (edge << 3);
}

void roadRibbon(std::vector<Vertex>& out, const TerrainSurface& surface, glm::dvec2 a, glm::dvec2 b,
                double width, bool highway, std::uint32_t paint, double arc, double mitreStart = 0.0,
                double mitreEnd = 0.0, Material material = Material::Asphalt, double lift = 0.0) {
    const auto start = a, end = b;
    const double limit = surface.step * surface.n;
    if (!town::cropLine(a, b, glm::dvec2(-width), glm::dvec2(limit + width))) return;
    const double length = glm::distance(a, b);
    if (length < 0.01) return;
    const glm::dvec2 along = (b - a) / length, across(-along.y, along.x);
    const glm::dvec2 side = across * (0.5 * width);
    const int steps = int(std::ceil(length / (surface.step * 2.0)));
    const glm::vec3 tone = material == Material::DirtTrack ? glm::vec3(1.0f, 0.92f, 0.80f)
        : glm::vec3(highway ? 0.66f : 0.79f);
    for (int k = 0; k < steps; ++k) {
        const glm::dvec2 p = glm::mix(a, b, double(k) / steps);
        const glm::dvec2 q = glm::mix(a, b, double(k + 1) / steps);
        const double startMitre = k == 0 && a == start ? mitreStart : 0.0;
        const double endMitre = k + 1 == steps && b == end ? mitreEnd : 0.0;
        const auto startShift = along * (0.5 * width * startMitre);
        const auto endShift = along * (0.5 * width * endMitre);
        const double pieceLength = length / steps;
        const double pieceArc = arc + glm::dot(p - start, along);
        drape::polygon(out, surface, {p - side - startShift, p + side + startShift,
                                     q + side + endShift, q - side - endShift},
                       lift > 0.0 ? lift : highway ? 0.45 : 0.3, [&](glm::dvec2 at, double y, glm::vec3 normal) {
            const double x = glm::dot(at - p, across);
            // Both sides of a mitred join use the same centreline distance for the paint phase.
            const double span = pieceLength + x * (endMitre - startMitre);
            const double u = span > 1e-6 ? (glm::dot(at - p, along) - x * startMitre) / span : 0.0;
            return Vertex{{float(at.x), float(y), float(at.y)}, normal,
                          {float(x), float(pieceArc + pieceLength * u)}, tone, std::uint32_t(material), paint};
        });
    }
}

}              

// The physical road is owned by the cell containing the centre of each
// eight-metre piece. Its shoulders can fall in a different streaming cell.
// Give each terrain triangle its own clipped pavement below the driving
// surface. This also covers any coarse terrain that cuts across the grade.
void addRoadBed(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell,
                const TerrainSurface& surface, const town::RoadView& view) {
    const auto origin = grid::cellOrigin(cell);
    const auto& net = plan.roads();
    for (const auto& ref : view.roads) {
        const auto& r = *ref.road;
        if (r.hood >= 0 || r.sidewalk > 0.0 || r.kind == town::RoadKind::Street) continue;
        const double half = r.width * 0.5;
        double arc = 0.0;
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const auto a = r.pts[k - 1] - origin, b = r.pts[k] - origin;
            const double start = arc;
            arc += glm::distance(a, b);
            if (glm::any(glm::greaterThan(glm::min(a, b), glm::dvec2(grid::kCellSize + half))) ||
                glm::any(glm::lessThan(glm::max(a, b), glm::dvec2(-half)))) continue;
            // Do not paint the waterbed, underpasses or a road below a viaduct.
            if (ref.seedId < net.roads.size() && std::any_of(net.viaducts.begin(), net.viaducts.end(),
                [&](const auto& v) { return v.road == ref.seedId && v.s0 < arc && v.s1 > start; })) continue;
            roadRibbon(out, surface, a, b, r.width, r.highwayRoute(), 0, start,
                       roadparts::halfTurn(r, k - 1), -roadparts::halfTurn(r, k),
                       r.dirt ? Material::DirtTrack : Material::Asphalt, 0.075);
        }
    }
}

bool hasLayoutBuildings(const town::Plan& plan, glm::ivec2 cell) {
    if (const auto* district = plan.metro().tile(cell))
        return district->use != town::District::Docks && district->use != town::District::Airport;
    return town::settlementDistrict(plan, cell) != town::District::Rural;
}

void addFarRoads(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin,
                 double size, const TerrainSurface& surface, bool smallTile) {
    const auto& net = plan.roads();
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        const town::Road& road = net.roads[i];
        if (!smallTile && road.kind == town::RoadKind::Street) continue;
        const bool major = road.highwayRoute() || road.kind == town::RoadKind::Ring;
        const double width = std::max(road.width, surface.step * (major ? .21 : .12));
        if (!net.near(i, origin + 0.5 * size, 0.5 * size + width)) continue;
        const auto paint = road.dirt ? 0u : roadPaint(road.kind, road.width, road.hood < 0);
        double arc = 0.0;
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const auto a = road.pts[k - 1], b = road.pts[k];
            roadRibbon(out, surface, a - origin, b - origin, width, major, paint, arc,
                       roadparts::halfTurn(road, k - 1), -roadparts::halfTurn(road, k),
                       road.dirt ? Material::DirtTrack : Material::Asphalt);
            arc += glm::distance(a, b);
        }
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
        const auto paint = roadPaint(highway ? town::RoadKind::Highway : town::RoadKind::Arterial,
                                     highway ? town::kHighwayWidth : 15.0, true);
        roadRibbon(out, surface, road.a - origin, road.b - origin, width, highway, paint, 0.0);
    }
    if (!smallTile) return;
    const auto drawLocal = [&](const town::Road& road) {
        const auto paint = road.dirt ? 0u : roadPaint(road.kind, road.width, road.hood < 0);
        double arc = 0.0;
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const auto a = road.pts[k - 1], b = road.pts[k];
            roadRibbon(out, surface, a - origin, b - origin, road.width, false, paint, arc,
                       roadparts::halfTurn(road, k - 1), -roadparts::halfTurn(road, k),
                       road.dirt ? Material::DirtTrack : Material::Asphalt);
            arc += glm::distance(a, b);
        }
    };
    const auto country = plan.countryRoads(origin - 8.0, origin + size + 8.0);
    for (const auto& ref : country.roads) drawLocal(*ref.road);
    if (hasLayoutBuildings(plan, town::layoutAt(origin))) {
        const auto layout = plan.roadLayout(town::layoutAt(origin));
        if (layout)
            for (const auto& road : layout->roads)
                if (road.kind != town::RoadKind::Highway && road.kind != town::RoadKind::Arterial) drawLocal(road);
    }
}

}                  
