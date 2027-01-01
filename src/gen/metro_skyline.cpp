#include "gen/metro_skyline.hpp"

#include "gen/terrain_drape.hpp"
#include "gen/motorway_merge.hpp"
#include "mesh.hpp"

#include <algorithm>

namespace gen {
namespace {

std::uint32_t roadPaint(town::RoadKind kind, double width, bool exterior) {
    constexpr std::uint32_t highway = 1u, ring = 2u, centre = 4u;
    if (kind == town::RoadKind::Highway) return highway;
    const auto stripe = kind == town::RoadKind::Ring ? ring : width >= 11.0 ? centre : 0u;
    const auto edge = exterior && width>=6. ? std::uint32_t(std::lround((width * 0.5 - 0.4) * 100.0)) : 0u;
    return stripe | (edge << 3);
}

void roadRibbon(std::vector<Vertex>& out, const TerrainSurface& surface, glm::dvec2 a, glm::dvec2 b,
                double width, bool highway, std::uint32_t paint, double arc, double mitreStart = 0.0,
                double mitreEnd = 0.0, Material material = Material::Asphalt, double lift = 0.0,
                double sidewalk = 0.0, const roadparts::MotorwayMerge* merge=nullptr) {
    // At distance use one continuous paving base. The higher asphalt
    // ribbons cover the inside and cut out every crossing, including
    // where two streets belong to different terrain tiles.
    if (sidewalk>0. && width>=8. && material==Material::Asphalt)
        roadRibbon(out,surface,a,b,width+2.*sidewalk,false,0,arc,mitreStart,mitreEnd,Material::Paving,.19);
    const auto start = a, end = b;
    const double limit = surface.step * surface.n;
    if (!town::cropLine(a, b, glm::dvec2(-width), glm::dvec2(limit + width))) return;
    const double length = glm::distance(a, b);
    if (length < 0.01) return;
    const glm::dvec2 along = (b - a) / length, across(-along.y, along.x);
    const int steps = int(std::ceil(length / (surface.step * 2.0)));
    const glm::vec3 tone = material == Material::DirtTrack ? glm::vec3(1.0f, 0.92f, 0.80f)
        : glm::vec3(highway ? 0.66f : 0.79f);
    for (int k = 0; k < steps; ++k) {
        const glm::dvec2 p = glm::mix(a, b, double(k) / steps);
        const glm::dvec2 q = glm::mix(a, b, double(k + 1) / steps);
        const double startMitre = k == 0 && a == start ? mitreStart : 0.0;
        const double endMitre = k + 1 == steps && b == end ? mitreEnd : 0.0;
        const double pieceLength = length / steps;
        const double pieceArc = arc + glm::dot(p - start, along);
        const auto side=[&](double s,double m) {
            return (across+along*m)*(merge ? merge->offset(s,.5*width) : .5*width);
        };
        const auto u=side(pieceArc,startMitre),v=side(pieceArc+pieceLength,endMitre);
        drape::polygon(out, surface, {p-u,p+u,q+v,q-v},
                       lift > 0.0 ? lift : highway ? 0.45 : 0.3, [&](glm::dvec2 at, double y, glm::vec3 normal) {
            const double x = glm::dot(at - p, across);

            const double span = pieceLength + x * (endMitre - startMitre);
            const double u = span > 1e-6 ? (glm::dot(at - p, along) - x * startMitre) / span : 0.0;
            return Vertex{{float(at.x), float(y), float(at.y)}, normal,
                          {float(x), float(pieceArc + pieceLength * u)}, tone, std::uint32_t(material), paint};
        });
    }
}

void streetCap(std::vector<Vertex>& out, const TerrainSurface& surface, glm::dvec2 p, double radius) {
    if (glm::any(glm::lessThan(p, glm::dvec2(-radius))) ||
        glm::any(glm::greaterThan(p, glm::dvec2(grid::kCellSize + radius)))) return;
    const int sides = radius > 4. ? 16 : 12;
    std::vector<glm::dvec2> ring;
    ring.reserve(sides);
    for (int i = 0; i < sides; ++i) {
        const double a = 2. * roadparts::kPi * i / sides;
        ring.push_back(p + radius * glm::dvec2(std::cos(a), std::sin(a)));
    }
    drape::polygon(out, surface, ring, .075, [&](glm::dvec2 at, double y, glm::vec3 normal) {
        return Vertex{{float(at.x), float(y), float(at.y)}, normal,
                      glm::vec2(at-p) + glm::vec2(roadparts::kJunctionUv, 0.f),
                      glm::vec3(.79f), std::uint32_t(Material::Asphalt), 0};
    });
}

}

void addRoadBed(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell,
                const TerrainSurface& surface, const town::RoadView& view) {
    const auto origin = grid::cellOrigin(cell);
    const auto& net = plan.roads();
    for (const auto& ref : view.roads) {
        const auto& r = *ref.road;
        const double half = r.width * 0.5;
        const auto merge=roadparts::motorwayEnds(origin,&plan,r);
        std::vector<std::pair<double,double>> spans;
        if (ref.seedId < net.roads.size()) {
            for (const auto& deck : net.viaducts)
                if (deck.road == ref.seedId) spans.emplace_back(deck.s0, deck.s1);
            std::sort(spans.begin(), spans.end());
        }
        if (r.sidewalk > 0. && !r.grade && !r.dirt && r.pts.size() >= 2 && spans.empty()) {
            streetCap(out, surface, r.pts.front() - origin, half);
            streetCap(out, surface, r.pts.back() - origin, half);
        }
        double arc = 0.0;
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const auto a = r.pts[k - 1] - origin, b = r.pts[k] - origin;
            const double start = arc;
            arc += glm::distance(a, b);
            if (glm::any(glm::greaterThan(glm::min(a, b), glm::dvec2(grid::kCellSize + half))) ||
                glm::any(glm::lessThan(glm::max(a, b), glm::dvec2(-half)))) continue;

            const auto bed = [&](double from, double to) {
                if (to - from < .01) return;
                const auto p = from == start ? a : glm::mix(a,b,(from-start)/(arc-start));
                const auto q = to == arc ? b : glm::mix(a,b,(to-start)/(arc-start));
                roadRibbon(out, surface, p, q, r.width, r.highwayRoute(), 0, from,
                           from == start ? roadparts::halfTurn(r, k - 1) : 0.,
                           to == arc ? -roadparts::halfTurn(r, k) : 0.,
                           r.dirt ? Material::DirtTrack : Material::Asphalt, .075,0.,merge.run ? &merge : nullptr);
            };
            double from = start;
            for (const auto& [lo,hi] : spans) {
                if (lo >= arc) break;
                if (hi <= from) continue;
                bed(from,lo);
                from = hi;
            }
            bed(from,arc);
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
        if (!net.near(i, origin + 0.5 * size, 0.5 * size + width + road.sidewalk)) continue;
        const auto paint = road.dirt ? 0u : roadPaint(road.kind, road.width, road.hood < 0);
        double arc = 0.0;
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const auto a = road.pts[k - 1], b = road.pts[k];
            roadRibbon(out, surface, a - origin, b - origin, width, major, paint, arc,
                       roadparts::halfTurn(road, k - 1), -roadparts::halfTurn(road, k),
                       road.dirt ? Material::DirtTrack : Material::Asphalt,0.,road.sidewalk);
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
        roadRibbon(out, surface, road.a - origin, road.b - origin, width, highway, paint, 0.,
                   0.,0.,Material::Asphalt,0.,highway ? 0. : 2.5);
    }
    if (!smallTile) return;
    const auto drawLocal = [&](const town::Road& road) {
        const auto paint = road.dirt ? 0u : roadPaint(road.kind, road.width, road.hood < 0);
        double arc = 0.0;
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const auto a = road.pts[k - 1], b = road.pts[k];
            roadRibbon(out, surface, a - origin, b - origin, road.width, false, paint, arc,
                       roadparts::halfTurn(road, k - 1), -roadparts::halfTurn(road, k),
                       road.dirt ? Material::DirtTrack : Material::Asphalt,0.,road.sidewalk);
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
