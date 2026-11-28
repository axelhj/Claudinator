#include "gen/road_mesh.hpp"

#include <doctest.h>

#include <cmath>
#include <map>
#include <set>

using namespace gen;

namespace {

// Horizontal area (m²) of the up-facing asphalt triangles.
double asphaltArea(const std::vector<Vertex>& v) {
    double area = 0.0;
    for (std::size_t i = 0; i + 2 < v.size(); i += 3) {
        if (v[i].material != std::uint32_t(Material::Asphalt) || v[i].normal.y < 0.5f) continue;
        const glm::dvec2 a(v[i].pos.x, v[i].pos.z), b(v[i + 1].pos.x, v[i + 1].pos.z),
            c(v[i + 2].pos.x, v[i + 2].pos.z);
        area += std::abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)) * 0.5;
    }
    return area;
}

// The roads' LOD 0 meshes of seed 42, per cell, built when first asked for.
struct RoadMeshes {
    town::Plan plan{42};
    std::map<std::pair<int, int>, std::vector<Vertex>> cells;

    // An up-facing triangle of `m` lies over world point p (in p's cell or one within 10 m,
    // since a piece belongs to the cell its middle is in).
    bool covered(glm::dvec2 p, Material m) {
        std::set<std::pair<int, int>> keys;
        for (const glm::dvec2 d : {glm::dvec2(0), glm::dvec2(10, 0), glm::dvec2(-10, 0), glm::dvec2(0, 10),
                                   glm::dvec2(0, -10)}) {
            const grid::CellCoord c = grid::cellAt(p.x + d.x, p.y + d.y);
            keys.insert({c.x, c.z});
        }
        for (const auto& key : keys) {
            auto it = cells.find(key);
            if (it == cells.end()) {
                std::vector<Vertex> v;
                addRoads(v, plan, {key.first, key.second}, 0);
                it = cells.emplace(key, std::move(v)).first;
            }
            const glm::dvec2 q = p - grid::cellOrigin({key.first, key.second});
            const std::vector<Vertex>& v = it->second;
            for (std::size_t i = 0; i + 2 < v.size(); i += 3) {
                if (v[i].material != std::uint32_t(m) || v[i].normal.y < 0.9f) continue;
                const glm::dvec2 a(v[i].pos.x, v[i].pos.z), b(v[i + 1].pos.x, v[i + 1].pos.z),
                    d(v[i + 2].pos.x, v[i + 2].pos.z);
                const auto side = [&](glm::dvec2 p0, glm::dvec2 p1) {
                    return (p1.x - p0.x) * (q.y - p0.y) - (p1.y - p0.y) * (q.x - p0.x);
                };
                const double s0 = side(a, b), s1 = side(b, d), s2 = side(d, a);
                if ((s0 >= 0 && s1 >= 0 && s2 >= 0) || (s0 <= 0 && s1 <= 0 && s2 <= 0)) return true;
            }
        }
        return false;
    }
};

}  // namespace

TEST_CASE("road meshes: on top of the ground, the same roads at every LOD") {
    const town::Plan plan(42);
    double area[2] = {0.0, 0.0};
    for (int z = -2; z <= 1; ++z)
        for (int x = -2; x <= 1; ++x) {
            const grid::CellCoord c{x, z};
            const glm::dvec2 o = grid::cellOrigin(c);
            for (int lod = 0; lod < 2; ++lod) {
                std::vector<Vertex> v;
                addRoads(v, plan, c, lod);
                CHECK(v.size() % 3 == 0);
                area[lod] += asphaltArea(v);
                if (lod != 0) continue;
                for (const Vertex& p : v)  // (the grass banks dip under the ground)
                    if (p.normal.y > 0.9f && p.material != std::uint32_t(Material::Ground))
                        CHECK(p.pos.y >= plan.island().ground(o + glm::dvec2(p.pos.x, p.pos.z)));
            }
        }
    CHECK(area[0] > 20000.0);  // downtown streets, ring and spokes
    CHECK(area[1] == doctest::Approx(area[0]).epsilon(0.02));
}

TEST_CASE("road meshes: no sidewalk across another road's carriageway (T-junction mouths)") {
    RoadMeshes meshes;
    const auto& roads = meshes.plan.roads().roads;
    int mouths = 0;
    // Wherever a road's centreline crosses the middle of another road's sidewalk, there is none.
    for (const town::Road& o : roads)
        for (const town::Road& r : roads) {
            if (&r == &o || r.sidewalk <= 0.0) continue;
            const double off = r.width * 0.5 + r.sidewalk * 0.5;
            for (std::size_t k = 1; k < r.pts.size(); ++k) {
                const glm::dvec2 a = r.pts[k - 1], b = r.pts[k], d = glm::normalize(b - a), n(-d.y, d.x);
                for (const double side : {-1.0, 1.0})
                    for (std::size_t j = 1; j < o.pts.size(); ++j) {
                        const auto x = town::segmentCross(o.pts[j - 1], o.pts[j], a + n * (side * off),
                                                          b + n * (side * off));
                        if (!x) continue;
                        ++mouths;
                        const glm::dvec2 m = glm::mix(o.pts[j - 1], o.pts[j], x->x);
                        bool raised = false;  // the highway up on its viaduct: the sidewalk runs on under
                        for (const town::Viaduct& v : meshes.plan.roads().viaducts)
                            raised = raised || (&roads[v.road] == &o && v.over(town::arcLength(o, m)));
                        if (raised) continue;
                        CAPTURE(m);
                        CHECK_FALSE(meshes.covered(m, Material::Concrete));
                    }
            }
        }
    CHECK(mouths > 1000);
}

TEST_CASE("road meshes: bends close, carriageway and sidewalks") {
    RoadMeshes meshes;
    const auto& roads = meshes.plan.roads().roads;
    int bends = 0;
    for (const town::Road& r : roads) {
        if (r.hood != 5 && r.hood != -1) continue;  // one neighbourhood and the main roads
        for (std::size_t i = 1; i + 1 < r.pts.size(); ++i) {
            const glm::dvec2 p = r.pts[i], a = glm::normalize(p - r.pts[i - 1]), b = glm::normalize(r.pts[i + 1] - p);
            const double turn = std::acos(std::clamp(glm::dot(a, b), -1.0, 1.0));
            if (turn < 0.15 || turn > 1.4) continue;  // 9 to 80 degrees
            bool alone = true;  // no other road near the bend
            for (const town::Road& o : roads)
                for (std::size_t k = 1; &o != &r && k < o.pts.size() && alone; ++k)
                    alone = town::segmentDistance(p, o.pts[k - 1], o.pts[k]) > 30.0;
            if (!alone) continue;
            ++bends;
            const glm::dvec2 mid = glm::normalize(a + b), n(-mid.y, mid.x);
            const double stretch = 1.0 / std::cos(turn * 0.5);  // along the mitre line
            for (const double side : {-1.0, 1.0})
                for (const double along : {-0.05, 0.05}) {
                    const glm::dvec2 q = p + mid * along;
                    CAPTURE(q);
                    CHECK(meshes.covered(q + n * (side * (r.width * 0.5 - 0.05) * stretch), Material::Asphalt));
                    if (r.sidewalk > 0.0)
                        CHECK(meshes.covered(q + n * (side * (r.width * 0.5 + r.sidewalk * 0.5) * stretch),
                                             Material::Concrete));
                }
        }
    }
    CHECK(bends > 10);
}
