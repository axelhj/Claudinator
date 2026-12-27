#pragma once
#include "gen/terrain_drape.hpp"
#include "plan.hpp"
#include "mesh.hpp"
#include <numbers>

namespace gen {
inline double pathRadius(double a) {
    return .616 + .063 * std::sin(3. * a + .46) + .038 * std::cos(5. * a);
}

inline glm::dvec2 parkGate(const town::MetroPark& park, bool positive) {
    const double extent = park.promenade.empty() ? pathRadius(positive ? 0. : std::numbers::pi) : .74;
    return park.centre + park.along * ((positive ? extent : -extent) * park.radius.x);
}

inline bool onTrail(const town::MetroPark* park, glm::dvec2 p, double room) {
    if (!park) return false;
    const auto d = p - park->centre;
    const glm::dvec2 side(-park->along.y, park->along.x);
    const auto q = glm::dvec2(glm::dot(d, park->along), glm::dot(d, side)) / park->radius;
    if (glm::length(d) < 14. + room ||
        (std::abs(q.x) <= .86 && std::abs(q.y) * park->radius.y < room + .8) ||
        (std::abs(q.y) <= .82 && std::abs(q.x) * park->radius.x < room + .8)) return true;
    const auto& path = park->promenade;
    if (!path.empty()) for (const auto end : {path.front(), path.back()}) {
        const auto entry = parkGate(*park, glm::dot(end - park->centre, park->along) > 0.);
        if (town::segmentDistance(p, entry, end) < room + .4) return true;
    }
    for (std::size_t k = 1; k < path.size(); ++k)
        if (town::segmentDistance(p, path[k - 1], path[k]) < room + 1.) return true;
    return std::abs(glm::length(q) - pathRadius(std::atan2(q.y, q.x))) * park->radius.y < room;
}

inline void addMonument(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    const auto origin = grid::cellOrigin(cell);
    const auto* park = plan.metroPark(town::layoutAt(origin + grid::kCellSize * .5));
    if (!park || grid::cellAt(park->centre.x, park->centre.y) != cell) return;
    const auto p = park->centre;
    const auto roads = plan.roadsNear(p - 22., p + 22.);
    for (const auto& ref : roads.roads)
        for (std::size_t i = 1; i < ref.road->pts.size(); ++i)
            if (town::segmentDistance(p, ref.road->pts[i - 1], ref.road->pts[i]) < ref.road->halfCorridor() + 10.) return;
    MeshBuilder m(out);
    const glm::vec3 base(float(p.x - origin.x), float(plan.island().ground(p)), float(p.y - origin.y));
    const Surface stone{Material::Concrete, {1.19f, 1.12f, .98f}}, slate{Material::Rock, {.54f, .59f, .62f}};
    const Surface brass{Material::Aluminum, {1.04f, .72f, .31f}}, patina{Material::StandingSeam, {.3f, .66f, .57f}};
    const auto drum = [&](float y, float radius, float height, const Surface& surface) {
        m.surface = surface;
        m.cylinder(base + glm::vec3(0, y, 0), radius, height, lod == 0 ? 32 : 16);
    };
    drum(-1.25f, 4.f, 1.42f, slate);
    for (int i = 1; i <= 4; ++i) drum(i * .17f, 4.f - i * .38f, .17f, stone);
    drum(.85f, 2.1f, .32f, slate);
    drum(1.17f, 1.82f, 2.22f, stone);
    drum(3.39f, 2.04f, .28f, brass);
    drum(3.67f, 1.55f, .56f, slate);
    drum(4.23f, 1.13f, 9.5f, stone);
    drum(13.73f, 1.34f, .34f, brass);
    drum(14.07f, 1.52f, .55f, stone);
    drum(14.62f, 1.18f, .34f, slate);
    if (!lod) for (int i = 0; i < 16; ++i) {
        const float a = i * .39269908f;
        m.surface = stone;
        m.cylinder(base + glm::vec3(1.1f * std::cos(a), 4.23f, 1.1f * std::sin(a)), .078f, 9.5f, 6);
    }
    for (int i = 0; i < 8; ++i) {
        const float a = i * .78539816f;
        const glm::vec3 n(std::cos(a), 0, std::sin(a)), tangent(-n.z, 0, n.x);
        m.surface = patina;
        m.beam(base + n * .26f + glm::vec3(0, 14.96f, 0), base + n * 1.58f + glm::vec3(0, 17.4f, 0),
               tangent * .23f, glm::normalize(n * 2.44f - glm::vec3(0, 1.32f, 0)) * .13f);
    }
    m.surface = brass;
    m.cone(base + glm::vec3(0, 14.96f, 0), .76f, 5.4f, 16);
}

inline void addTrails(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
                      const TerrainSurface& surface) {
    const auto origin = grid::cellOrigin(cell);
    const auto* park = plan.metroPark(town::layoutAt(origin + grid::kCellSize * .5));
    if (!park) return;
    constexpr int steps = 400;
    const glm::dvec2 side(-park->along.y, park->along.x);
    if (park->pitch && park->onPitch(origin + grid::kCellSize * .5, grid::kCellSize * .71)) {
        const auto centre = *park->pitch - origin;
        const auto half = town::MetroPark::pitchHalf;
        const auto strip = [&](glm::dvec2 a, glm::dvec2 b, double width, bool grass = false, float tone = 1.f) {
            const auto v = glm::normalize(b - a);
            const auto n = glm::dvec2(-v.y, v.x) * width;
            const auto local = [&](glm::dvec2 q) { return centre + q.x * park->along + q.y * side; };
            drape::polygon(out, surface, {local(a-n), local(b-n), local(b+n), local(a+n)},
                grass ? .009 : .034, [&](glm::dvec2 q, double y, glm::vec3 normal) {
                    return Vertex{{float(q.x), float(y), float(q.y)}, normal, {0,0},
                        grass ? glm::vec3(.83f,1.14f,.95f)*tone : glm::vec3(1.35f),
                        std::uint32_t(grass ? Material::Ground : Material::TrimPaint), 0};
                });
        };
        for (int i = -7; i < 7; ++i)
            strip({std::max(-half.x-2., i*4.),0}, {std::min(half.x+2., i*4.+4.),0},
                  half.y + 2., true, (i & 1) ? 1.18f : .89f);
        for (double s : {-1.,1.}) {
            const double x = s*half.x, y = s*half.y;
            strip({x,-half.y}, {x,half.y}, .085);
            strip({-half.x,y}, {half.x,y}, .085);
            strip({x,-7}, {x-6*s,-7}, .08);
            strip({x,7}, {x-6*s,7}, .08);
            strip({x-6*s,-7}, {x-6*s,7}, .08);
        }
        strip({0,-half.y}, {0,half.y}, .085);
        const auto circle = [](int i) {
            const double a = i * std::numbers::pi / 16.;
            return 4.5 * glm::dvec2(std::cos(a), std::sin(a));
        };
        for (int i = 0; i < 32; ++i) strip(circle(i), circle(i+1), .08);
    }
    const auto point = [&](int i) {
        const double a = 2. * std::numbers::pi * i / steps;
        return park->centre - origin + pathRadius(a) *
            (park->along * (std::cos(a) * park->radius.x) + side * (std::sin(a) * park->radius.y));
    };
    const auto pave = [&](std::vector<glm::dvec2> polygon, double lift) {
        drape::polygon(out, surface, polygon, lift + (lod == 0 ? .045 : .095),
            [&](glm::dvec2 q, double y, glm::vec3 normal) {
                return Vertex{{float(q.x), float(y), float(q.y)}, normal, glm::vec2(q + origin),
                    {1.06f, .97f, .82f}, std::uint32_t(Material::Paving), 0};
            });
    };
    const auto centre = park->centre - origin;
    const auto walk = [&](glm::dvec2 a, glm::dvec2 b, double width, double lift) {
        if (glm::distance(a, b) < .01) return;
        const auto axis = glm::normalize(b - a);
        const auto n = glm::dvec2(-axis.y, axis.x) * width;
        pave({a - n, b - n, b + n, a + n}, lift);
    };
    const auto& path = park->promenade;
    walk(parkGate(*park, false) - origin, parkGate(*park, true) - origin, 2.22, .008);
    const auto north = centre + side * (park->radius.y * pathRadius(std::numbers::pi * .5));
    auto south = centre - side * (park->radius.y * pathRadius(-std::numbers::pi * .5));
    if (!path.empty()) {
        const auto nearest = std::min_element(path.begin(), path.end(), [&](auto a, auto b) {
            return std::abs(glm::dot(a - park->centre, park->along)) < std::abs(glm::dot(b - park->centre, park->along));
        });
        south = *nearest - origin;
    }
    walk(south, north, 1.94, .017);
    for (std::size_t i = 1; i < path.size(); ++i) {
        const auto a = path[i - 1] - origin, b = path[i] - origin;
        const auto offset = [&](std::size_t k) {
            const auto v = glm::normalize(path[std::min(path.size() - 1, k + 1)] - path[k == 0 ? k : k - 1]);
            return glm::dvec2(-v.y, v.x) * 2.65;
        };
        const auto u = offset(i - 1), v = offset(i);
        pave({a - u, b - v, b + v, a + u}, .028);
    }
    if (!path.empty()) {
        for (auto end : {path.front(), path.back()})
            walk(end - origin, parkGate(*park, glm::dot(end - park->centre, park->along) > 0.) - origin, 1.85, .041);
    }
    std::vector<glm::dvec2> plaza;
    for (int i = 0; i < 32; ++i) {
        const double a = i * std::numbers::pi / 16.;
        plaza.push_back(centre + 14. * glm::dvec2(std::cos(a), std::sin(a)));
    }
    pave(std::move(plaza), .054);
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
}
