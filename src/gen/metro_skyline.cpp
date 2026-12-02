#include "gen/metro_skyline.hpp"

#include "gen/terrain_drape.hpp"
#include "gen/cell.hpp"
#include "gen/facade.hpp"
#include "mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <optional>

namespace gen {
namespace {

struct SkyType {
    int blocks;
    float heightMin, heightMax, halfMin, halfMax;
};

SkyType skylineOf(town::District d) {
    switch (d) {
        case town::District::Downtown: return {245, 35, 108, 9, 20};
        case town::District::Midtown: return {186, 22, 86, 9, 20};
        case town::District::Commercial: return {95, 14, 57, 10, 22};
        case town::District::InnerResidential: return {193, 21, 83, 8, 17};
        case town::District::Suburb: return {36, 4, 9, 5, 12};
        case town::District::Upscale: return {18, 4, 12, 6, 12};
        case town::District::Industrial: return {30, 7, 16, 15, 40};
        case town::District::Docks: return {12, 6, 14, 14, 34};
        default: return {};
    }
}

constexpr int kQuarterCount = 16;
std::array<glm::dvec2, kQuarterCount> quarters(std::uint64_t seed, glm::ivec2 cell) {
    Rng r(rng::hash(seed, 0x54B014, cell.x, cell.y));
    const glm::dvec2 origin = glm::dvec2(cell) * town::kLayoutSize;
    std::array<glm::dvec2, kQuarterCount> out;
    for (int i = 0; i < kQuarterCount; ++i) {
        glm::dvec2 p(0.0);
        double best = -1.0;
        for (int n = 0; n < 8; ++n) {
            const double x = r.uniform(.08f, .92f), z = r.uniform(.08f, .92f);
            const glm::dvec2 q = origin + glm::dvec2(x, z) * town::kLayoutSize;
            double gap = town::kLayoutSize;
            for (int j = 0; j < i; ++j) gap = std::min(gap, glm::distance(q, out[j]));
            if (gap > best) best = gap, p = q;
        }
        out[i] = p;
    }
    return out;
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

bool usePlannedSkyline(const town::Plan& plan, glm::dvec2 origin, double size) {
    if (size != town::kLayoutSize) return false;
    const auto middle = origin + size * 0.5;
    const auto* district = plan.metro().tile(town::layoutAt(middle));
    if (!district || district->use == town::District::Docks || district->use == town::District::Airport) return false;
    return glm::distance(middle, plan.metro().metros()[district->metro].centre) < 4500.0;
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
        const double width = std::max(highway ? town::kHighwayWidth : 15.0, surface.step * (highway ? .28 : .13));
        roadRibbon(out, surface, road.a - origin, road.b - origin, width, highway);
    }
    if (!smallTile) return;
    if (usePlannedSkyline(plan, origin, size)) {
        const auto layout = plan.layout(town::layoutAt(origin));
        if (layout)
            for (const auto& road : layout->roads) {
                if (road.kind == town::RoadKind::Highway || road.kind == town::RoadKind::Arterial) continue;
                for (std::size_t k = 1; k < road.pts.size(); ++k)
                    roadRibbon(out, surface, road.pts[k - 1] - origin, road.pts[k] - origin, road.width, false);
            }
        return;
    }
    const auto* district = metro.tile(town::layoutAt(origin + size * .5));
    if (!district || district->use == town::District::Docks || district->use == town::District::Airport) return;
    const auto sites = quarters(plan.seed(), district->cell);
    for (const auto& road : town::metroSeams(plan, district->cell)) {
        roadRibbon(out, surface, road.pts.front() - origin, road.pts.back() - origin, road.width, false);
        const auto tail = road.pts.back();
        const auto nearest = std::min_element(sites.begin(), sites.end(), [&](glm::dvec2 a, glm::dvec2 b) {
            return glm::distance(a, tail) < glm::distance(b, tail);
        });
        if (plan.island().shore(*nearest) > 180.0)
            roadRibbon(out, surface, tail - origin, *nearest - origin, road.width, false);
    }
    for (std::size_t i = 1; i < sites.size(); ++i) {
        const auto a = sites[i];
        if (plan.island().shore(a) < 160.0 || town::slopeAt(plan.island(), a) > .14) continue;
        double best = 780.0;
        glm::dvec2 previous = a;
        for (std::size_t j = 0; j < i; ++j) {
            const auto b = sites[j];
            const double d = glm::distance(a, b);
            if (d < best && plan.island().shore(b) > 160.0) best = d, previous = b;
        }
        if (previous == a) continue;
        const auto d = previous - a;
        const double bow = i % 2 == 0 ? .13 : -.11;
        const auto middle = (a + previous) * .5 + glm::dvec2(-d.y, d.x) * bow;
        if (town::slopeAt(plan.island(), middle) > .16 || plan.onAirfield(middle, 150.0)) continue;
        roadRibbon(out, surface, a - origin, middle - origin, 12.0, false);
        roadRibbon(out, surface, middle - origin, previous - origin, 12.0, false);
    }
}

void addMetroSkyline(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin, double size) {
    const auto& metro = plan.metro();
    if (metro.metros().empty() || usePlannedSkyline(plan, origin, size)) return;
    const auto lo = town::layoutAt(origin);
    const auto hi = town::layoutAt(origin + size - 0.01);
    MeshBuilder mesh(out);
    for (int z = lo.y; z <= hi.y; ++z)
        for (int x = lo.x; x <= hi.x; ++x) {
            const auto* tile = metro.tile({x, z});
            if (!tile) continue;
            const auto shape = skylineOf(tile->use);
            if (shape.blocks == 0) continue;
            const auto& roads = metro.roadsIn({x, z});
            Rng r(rng::hash(plan.seed(), 0x54B015, x, z));
            const auto centres = quarters(plan.seed(), {x, z});
            const auto open = [&](glm::dvec2 p, float clearance) {
                if (p.x < origin.x || p.x >= origin.x + size || p.y < origin.y || p.y >= origin.y + size ||
                    plan.island().shore(p) < 120.0 || town::hoodAt(plan.island(), plan.hoods(), p).hood >= 0 ||
                    town::slopeAt(plan.island(), p) > 0.12 || plan.onAirfield(p, clearance) ||
                    plan.onHarbour(p, clearance) || plan.nearRail(p, clearance)) return false;
                return std::none_of(roads.begin(), roads.end(), [&](std::size_t id) {
                    const auto& road = metro.roads()[id];
                    return town::segmentDistance(p, road.a, road.b) < 13.0 + clearance;
                });
            };
            const auto pad = [&](glm::dvec2 p, glm::dvec2 u, glm::dvec2 v) -> std::optional<glm::vec2> {
                double lo = plan.island().ground(p), hi = lo;
                for (const double a : {-1.0, 1.0})
                    for (const double b : {-1.0, 1.0}) {
                        const double h = plan.island().ground(p + a * u + b * v);
                        lo = std::min(lo, h);
                        hi = std::max(hi, h);
                    }
                if (hi - lo > kMaxPadDrop) return std::nullopt;
                return glm::vec2(lo - 0.4, hi);
            };
            const auto seams = size == town::kLayoutSize ? town::metroSeams(plan, {x, z}) : std::vector<town::Road>{};
            const auto awayFromSeams = [&](glm::dvec2 p, double room) {
                return std::none_of(seams.begin(), seams.end(), [&](const town::Road& road) {
                    return town::segmentDistance(p, road.pts.front(), road.pts.back()) < 50.0 + room;
                });
            };
            for (const auto& road : seams) {
                const auto a = road.pts.front(), b = road.pts.back();
                const auto along = glm::normalize(b - a);
                const glm::dvec2 side(-along.y, along.x);
                for (double offset = 19.0; offset < glm::distance(a, b) - 16.0; offset += 32.0)
                    for (const double sign : {-1.0, 1.0}) {
                        const auto base = a + along * offset + side * (sign * 24.0);
                        Rng frontage(rng::hash(plan.seed(), 0x5E4F, int(base.x), int(base.y)));
                        if (frontage.chance(.12f)) continue;
                        const auto p = base + along * double(frontage.uniform(-4.0f, 4.0f)) + side * double(frontage.uniform(-4.0f, 4.0f));
                        const float w = frontage.uniform(7.5f, 12.0f), d = frontage.uniform(7.5f, 12.0f);
                        if (!open(p, std::hypot(w, d))) continue;
                        const auto foundation = pad(p, {w, 0.0}, {0.0, d});
                        if (!foundation) continue;
                        const float h = frontage.uniform(4.0f, 9.0f), tone = frontage.uniform(.55f, .95f);
                        const glm::vec2 at(p - origin);
                        mesh.surface = {Material::Concrete, glm::vec3(.62f, .59f, .56f) * tone};
                        mesh.box({at.x, (foundation->x + foundation->y + h) * .5f, at.y},
                                 {w, (foundation->y + h - foundation->x) * .5f, d}, kNoBottom);
                    }
            }
            // Low rows give the tall buildings a continuous city beneath them. Leave lanes
            // between rows and occasional parks, with wider spacing around the warehouses.
            if (shape.blocks > 0 && tile->use != town::District::Docks) {
                Rng rows(rng::hash(plan.seed(), 0x7EA4, x, z));
                const bool industrial = tile->use == town::District::Industrial;
                const bool leafy = tile->use == town::District::Suburb || tile->use == town::District::Upscale;
                const int columns = industrial ? 2 : leafy && size == town::kLayoutSize ? 5 : 4, rowsPerBlock = industrial ? 3 : 4;
                for (int i = 0; i < int(centres.size()); ++i) {
                    const glm::dvec2 c = centres[i];
                    const double a = rows.uniform(0.0f, 6.2831853f);
                    const glm::dvec2 u(std::cos(a), std::sin(a)), v(-u.y, u.x);
                    for (int block = 0; block < columns * rowsPerBlock; ++block) {
                        const double along = (block % columns - 0.5 * (columns - 1)) * (industrial ? 152.0 : leafy ? 68.0 : 108.0);
                        const double across = (block / columns - 0.5 * (rowsPerBlock - 1)) * (leafy ? 55.0 : 80.0);
                        const auto p = c + u * (along + rows.uniform(-15.0f, 15.0f)) + v * (across + rows.uniform(-13.0f, 13.0f));
                        const float longHalf = rows.uniform(leafy ? 7.0f : 40.0f, industrial ? 63.0f : leafy ? 20.0f : 51.0f);
                        const float shortHalf = rows.uniform(leafy ? 5.0f : 19.0f, industrial ? 31.0f : leafy ? 12.0f : 25.0f);
                        const float h = rows.uniform(leafy ? 3.2f : 4.5f, leafy ? 6.8f : 11.0f);
                        const float tone = rows.uniform(.68f, 1.35f);
                        const bool park = rows.chance(leafy ? 0.15f : 0.07f);
                        const double room = std::hypot(longHalf, shortHalf);
                        if (park || !awayFromSeams(p, room) || !open(p, room)) continue;
                        const auto foundation = pad(p, u * double(longHalf), v * double(shortHalf));
                        if (!foundation) continue;
                        const float base = foundation->x, top = foundation->y + h;
                        const glm::vec2 at(p - origin);
                        const std::size_t first = mesh.size();
                        mesh.surface = {Material::Concrete, glm::vec3(.48f, .43f, .38f) * tone};
                        mesh.box({0, (base + top) * .5f, 0}, {longHalf, (top - base) * .5f, shortHalf}, kNoBottom & ~kTop);
                        mesh.surface = {Material::Shingles, glm::vec3(.76f, .79f, .83f) * tone};
                        if (leafy && size == town::kLayoutSize) {
                            const Surface wall{Material::Concrete, glm::vec3(.48f, .43f, .38f) * tone};
                            mesh.gableRoof({-longHalf, -shortHalf}, {longHalf, shortHalf}, top,
                                           0.35f * shortHalf, true, 0.0f, &wall);
                        } else {
                            mesh.box({0, top - .15f, 0}, {longHalf, .15f, shortHalf}, kTop);
                        }
                        for (std::size_t k = first; k < mesh.size(); ++k) {
                            auto& x = out[k];
                            const glm::vec2 p = at + glm::vec2(u * double(x.pos.x) + v * double(x.pos.z));
                            const glm::vec2 n(u * double(x.normal.x) + v * double(x.normal.z));
                            x.pos.x = p.x, x.pos.z = p.y;
                            x.normal.x = n.x, x.normal.z = n.y;
                        }
                    }
                }
            }
            for (int i = 0; i < shape.blocks; ++i) {
                const double px = r.uniform(-152.0f, 152.0f), pz = r.uniform(-152.0f, 152.0f);
                const glm::dvec2 p = centres[i % centres.size()] + glm::dvec2(px, pz);
                const float h = r.uniform(shape.heightMin, shape.heightMax), w = r.uniform(shape.halfMin, shape.halfMax);
                const float tint = r.uniform(0.42f, 0.7f);
                if (!awayFromSeams(p, w * 1.25f) || !open(p, w * 1.25f)) continue;
                mesh.surface = {i % 3 == 0 ? Material::Brick : Material::Concrete, glm::vec3(tint)};
                const auto foundation = pad(p, {w, 0.0}, {0.0, w * .8});
                if (!foundation) continue;
                const float ground = foundation->y, base = foundation->x;
                const glm::vec2 at(p - origin);
                const float baseHeight = h > 32.0f && i % 3 == 0 ? h * .86f : h;
                if (h > 14.0f)
                    mesh.windowId = paintedFacadeId(3.0f, 3.65f, defaultWindow(WindowKind::Ribbon), unsigned(i) & 3u);
                mesh.box({at.x, (base + ground + baseHeight) * .5f, at.y}, {w, (ground + baseHeight - base) * .5f, w * .8f}, kNoBottom & ~kTop);
                mesh.windowId = 0;
                mesh.box({at.x, ground + baseHeight - .22f, at.y}, {w, .22f, w * .8f}, kTop);
                if (baseHeight < h)
                    mesh.box({at.x, ground + (baseHeight + h) * .5f, at.y}, {w * .72f, (h - baseHeight) * .5f, w * .67f}, kNoBottom);
            }
        }
}

}  // namespace gen
