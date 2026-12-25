#include "gen/road_mesh.hpp"
#include "gen/road_parts.hpp"
#include "shared_plan.hpp"
#include <doctest.h>
#include <cmath>
#include <map>
#include <set>
using namespace gen;
namespace {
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
struct RoadMeshes {
    struct Cell {
        std::vector<Vertex> v;
        std::map<std::pair<int, int>, std::vector<std::uint32_t>> grid;                         
    };
    const town::Plan& plan = plan42();
    std::map<std::pair<int, int>, Cell> cells;
    const Cell& cell(std::pair<int, int> key) {
        auto it = cells.find(key);
        if (it != cells.end()) return it->second;
        Cell c;
        addRoads(c.v, plan, {key.first, key.second}, 0);
        for (std::uint32_t i = 0; i + 2 < c.v.size(); i += 3) {
            if (c.v[i].normal.y < 0.5f) continue;                                                      
            glm::vec3 lo = glm::min(glm::min(c.v[i].pos, c.v[i + 1].pos), c.v[i + 2].pos);
            glm::vec3 hi = glm::max(glm::max(c.v[i].pos, c.v[i + 1].pos), c.v[i + 2].pos);
            for (int z = int(std::floor(lo.z / 4.0f)); z <= int(std::floor(hi.z / 4.0f)); ++z)
                for (int x = int(std::floor(lo.x / 4.0f)); x <= int(std::floor(hi.x / 4.0f)); ++x) c.grid[{x, z}].push_back(i);
        }
        return cells.emplace(key, std::move(c)).first->second;
    }
    float top = -1e9f;
    bool covered(glm::dvec2 p, Material m) {
        top = -1e9f;
        bool hit = false;
        std::set<std::pair<int, int>> keys;
        for (const double dx : {-25.0, 0.0, 25.0})
            for (const double dz : {-25.0, 0.0, 25.0}) {
                const grid::CellCoord c = grid::cellAt(p.x + dx, p.y + dz);
                keys.insert({c.x, c.z});
            }
        for (const auto& key : keys) {
            const Cell& c = cell(key);
            const glm::dvec2 q = p - grid::cellOrigin({key.first, key.second});
            const auto bucket = c.grid.find({int(std::floor(q.x / 4.0)), int(std::floor(q.y / 4.0))});
            if (bucket == c.grid.end()) continue;
            const std::vector<Vertex>& v = c.v;
            for (const std::uint32_t i : bucket->second) {
                if (v[i].material != std::uint32_t(m)) continue;
                const glm::dvec2 a(v[i].pos.x, v[i].pos.z), b(v[i + 1].pos.x, v[i + 1].pos.z),
                    d(v[i + 2].pos.x, v[i + 2].pos.z);
                const auto side = [&](glm::dvec2 p0, glm::dvec2 p1) {
                    return (p1.x - p0.x) * (q.y - p0.y) - (p1.y - p0.y) * (q.x - p0.x);
                };
                const double s0 = side(a, b), s1 = side(b, d), s2 = side(d, a);
                if ((s0 >= 0 && s1 >= 0 && s2 >= 0) || (s0 <= 0 && s1 <= 0 && s2 <= 0)) {
                    hit = true;
                    const double w = s0 + s1 + s2;
                    if (w != 0.0) top = std::max(top, float((s1 * v[i].pos.y + s2 * v[i + 1].pos.y + s0 * v[i + 2].pos.y) / w));
                }
            }
        }
        return hit;
    }
};
RoadMeshes& sharedMeshes() {
    static RoadMeshes meshes;
    return meshes;
}
}              

TEST_CASE("road meshes: on top of the ground, the same roads at every LOD") {
    const town::Plan& plan = plan42();
    double area[3] = {};
    int paint[3] = {};
    for (int z = -2; z <= 1; ++z)
        for (int x = -2; x <= 1; ++x) {
            const grid::CellCoord c{x, z};
            const glm::dvec2 o = grid::cellOrigin(c);
            for (int lod = 0; lod < 3; ++lod) {
                std::vector<Vertex> v;
                addRoads(v, plan, c, lod);
                CHECK(v.size() % 3 == 0);
                area[lod] += asphaltArea(v);
                paint[lod] += int(std::count_if(v.begin(), v.end(), [](const Vertex& p) { return p.material == std::uint32_t(Material::TrimPaint); }));
                if (lod != 0) continue;
                for (const Vertex& p : v)                                           
                    if (p.normal.y > 0.9f && p.material != std::uint32_t(Material::Ground))
                        CHECK(p.pos.y >= plan.island().ground(o + glm::dvec2(p.pos.x, p.pos.z)));
            }
        }
    CHECK(area[0] > 20000.0);                                      
    CHECK(area[1] == doctest::Approx(area[0]).epsilon(0.02));
    for (const int count : paint) CHECK(count > 0);
}

TEST_CASE("road meshes: no sidewalk across another road's carriageway (T-junction mouths)") {
    RoadMeshes& meshes = sharedMeshes();
    const auto& roads = meshes.plan.roads().roads;
    int mouths = 0;
    std::vector<std::pair<glm::dvec2, glm::dvec2>> box;
    for (const town::Road& r : roads) {
        glm::dvec2 lo(1e18), hi(-1e18);
        for (const glm::dvec2 p : r.pts) lo = glm::min(lo, p), hi = glm::max(hi, p);
        box.push_back({lo - r.halfCorridor(), hi + r.halfCorridor()});
    }
    for (const town::Road& o : roads)
        for (const town::Road& r : roads) {
            if (&r == &o || r.sidewalk <= 0.0) continue;
            const auto& bo = box[std::size_t(&o - roads.data())];
            const auto& br = box[std::size_t(&r - roads.data())];
            if (glm::any(glm::lessThan(bo.second, br.first)) || glm::any(glm::lessThan(br.second, bo.first))) continue;
            const double off = r.width * 0.5 + r.sidewalk * 0.5;
            for (std::size_t k = 1; k < r.pts.size(); ++k) {
                const glm::dvec2 a = r.pts[k - 1], b = r.pts[k], d = glm::normalize(b - a), n(-d.y, d.x);
                for (const double side : {-1.0, 1.0})
                    for (std::size_t j = 1; j < o.pts.size(); ++j) {
                        const auto x = town::segmentCross(o.pts[j - 1], o.pts[j], a + n * (side * off),
                                                          b + n * (side * off));
                        if (!x) continue;
                        const glm::dvec2 m = glm::mix(o.pts[j - 1], o.pts[j], x->x);
                        if (glm::length(m - grid::kTownCentre) > 2500.0) continue;                         
                        ++mouths;
                        bool raised = false;                                                              
                        for (const town::Viaduct& v : meshes.plan.roads().viaducts)
                            raised = raised || (&roads[v.road] == &o && v.over(town::arcLength(o, m)));
                        if (raised) continue;
                        INFO("m ", m.x, " ", m.y, " o ", &o - roads.data(), " r ", &r - roads.data(), " ends ", o.pts.front().x, " ", o.pts.front().y, " / ", o.pts.back().x, " ", o.pts.back().y);
                        CHECK_FALSE(meshes.covered(m, Material::Paving));
                    }
            }
        }
    CHECK(mouths > 400);
}

namespace {
void checkBends(bool exhaustive) {
    RoadMeshes& meshes = sharedMeshes();
    const auto& roads = meshes.plan.roads().roads;
    std::vector<std::pair<glm::dvec2, glm::dvec2>> bounds;
    for (const auto& road : roads) {
        glm::dvec2 lo(1e18), hi(-1e18);
        for (const auto point : road.pts) lo = glm::min(lo, point), hi = glm::max(hi, point);
        bounds.push_back({lo, hi});
    }
    int bends = 0;
    for (const town::Road& r : roads) {
        if (!exhaustive && bends >= 12) break;
        if (r.hood != 5 && r.hood != -1) continue;                                         
        for (std::size_t i = 1; i + 1 < r.pts.size() && (exhaustive || bends < 12); ++i) {
            const glm::dvec2 p = r.pts[i], a = glm::normalize(p - r.pts[i - 1]), b = glm::normalize(r.pts[i + 1] - p);
            const double turn = std::acos(std::clamp(glm::dot(a, b), -1.0, 1.0));
            if (turn < 0.15 || turn > 1.4) continue;                    
            bool alone = true;                                
            for (std::size_t j = 0; j < roads.size() && alone; ++j) {
                const auto& o = roads[j];
                if (&o == &r || glm::any(glm::lessThan(p, bounds[j].first - 30.0)) ||
                    glm::any(glm::greaterThan(p, bounds[j].second + 30.0))) continue;
                for (std::size_t k = 1; k < o.pts.size() && alone; ++k)
                    alone = town::segmentDistance(p, o.pts[k - 1], o.pts[k]) > 30.0;
            }
            if (!alone) continue;
            ++bends;
            const glm::dvec2 mid = glm::normalize(a + b), n(-mid.y, mid.x);
            const double stretch = 1.0 / std::cos(turn * 0.5);                         
            for (const double side : {-1.0, 1.0})
                for (const double along : {-0.05, 0.05}) {
                    const glm::dvec2 q = p + mid * along;
                    CAPTURE(q);
                    CHECK(meshes.covered(q + n * (side * (r.width * 0.5 - 0.05) * stretch), Material::Asphalt));
                    if (r.sidewalk > 0.0)
                        CHECK(meshes.covered(q + n * (side * (r.width * 0.5 + r.sidewalk * 0.5) * stretch),
                                             Material::Paving));
                }
        }
    }
    CHECK(bends > 10);
}

}
TEST_CASE("road meshes: representative isolated bends close across road and sidewalk") { checkBends(false); }
TEST_CASE("road meshes: bends close, carriageway and sidewalks" * doctest::test_suite("full")) { checkBends(true); }

TEST_CASE("road meshes: no holes where pavements meet (junctions downtown, cul-de-sac mouths)" * doctest::test_suite("full")) {
    RoadMeshes& meshes = sharedMeshes();
    const std::vector<town::Road>& roads = meshes.plan.roads().roads;
    std::map<std::pair<long long, long long>, int> shared;
    for (const town::Road& r : roads)
        for (const glm::dvec2 p : r.pts) ++shared[{std::llround(p.x * 100.0), std::llround(p.y * 100.0)}];
    std::map<std::pair<long long, long long>, std::vector<glm::dvec2>> spots;                    
    const auto bucket = [](glm::dvec2 p) { return std::make_pair(std::llround(p.x / 32.0), std::llround(p.y / 32.0)); };
    for (const town::Road& r : roads) {
        if (r.sidewalk <= 0.0) continue;
        for (const glm::dvec2 p : r.pts)
            if (r.hood == 0 && shared[{std::llround(p.x * 100.0), std::llround(p.y * 100.0)}] > 1 && glm::length(p) < 600.0)
                spots[bucket(p)].push_back(p);
        if (r.deadEnd && glm::length(r.pts.back()) < 1000.0) spots[bucket(r.pts.back())].push_back(r.pts.back());
    }
    const auto nearSpot = [&](glm::dvec2 p) {
        const auto [bx, bz] = bucket(p);
        for (long long dx = -1; dx <= 1; ++dx)
            for (long long dz = -1; dz <= 1; ++dz) {
                const auto it = spots.find({bx + dx, bz + dz});
                if (it == spots.end()) continue;
                for (const glm::dvec2 s : it->second)
                    if (glm::length(p - s) < 16.0) return true;
            }
        return false;
    };
    std::map<std::uint64_t, town::RoadView> views;
    const auto thirdRoadBuffer = [&](const town::Road& self, glm::dvec2 p) {
        const auto cell = grid::cellAt(p.x, p.y);
        auto it = views.find(grid::key(cell));
        if (it == views.end()) it = views.emplace(grid::key(cell), meshes.plan.roadsNear(cell, 40.0)).first;
        for (const auto& ref : it->second.roads) {
            const auto& other = *ref.road;
            if (&other == &self) continue;
            bool incident = false;
            for (const auto a : self.pts)
                if (glm::distance(a, p) < 32.0)
                    for (const auto b : other.pts) incident = incident || glm::distance(a, b) < 1e-6;
            if (incident) continue;
            // Whole walk strips stop at midpoint clearance sw+0.8; add half-width
            // and the half-metre run-sampling error to bound their Ground buffer.
            const double clearance = self.sidewalk * 1.5 + 0.8 + 0.5;
            for (std::size_t k = 1; k < other.pts.size(); ++k)
                if (town::segmentDistance(p, other.pts[k-1], other.pts[k]) < other.width * 0.5 + clearance) return true;
        }
        return false;
    };
    int points = 0, holes = 0, buffered = 0;
    for (const town::Road& r : roads) {
        if (r.sidewalk <= 0.0) continue;
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const glm::dvec2 a = r.pts[k - 1], b = r.pts[k], t = glm::normalize(b - a), n(-t.y, t.x);
            const double len = glm::length(b - a);
            if (!nearSpot(a) && !nearSpot(b) && len < 40.0) continue;
            for (double s = 0.5; s < len; s += 1.0)
                for (double o = -r.halfCorridor() + 0.25; o < r.halfCorridor(); o += 0.5) {
                    const glm::dvec2 p = a + t * s + n * o;
                    if (!nearSpot(p)) continue;
                    ++points;
                    if (meshes.covered(p, Material::Asphalt) || meshes.covered(p, Material::Paving)) continue;
                    if (std::abs(o) > r.width * 0.5 && thirdRoadBuffer(r, p)) { ++buffered; --points; continue; }
                    ++holes;
                    if (holes < 40) {
                        FAIL_CHECK("a hole at " << p.x << " " << p.y);
                    }
                }
        }
    }
    MESSAGE(points, " pavement points, ", buffered, " intentional third-road buffer points");
    CHECK(points > 40000);
    CHECK(holes == 0);
}

TEST_CASE("road meshes: a road's edge across a junction's mouth shows no bank or pale skirt" * doctest::test_suite("full")) {
    RoadMeshes& meshes = sharedMeshes();
    const std::vector<town::Road>& roads = meshes.plan.roads().roads;
    int mouths = 0, points = 0;
    for (const town::Road& r : roads) {
        if (r.sidewalk > 0.0 || r.kind == town::RoadKind::Highway) continue;
        for (const glm::dvec2 v : r.pts) {
            if (glm::length(v) > 1500.0) continue;
            for (const town::Road& o : roads) {
                if (&o == &r || roadparts::liftOf(o.kind) >= roadparts::liftOf(r.kind)) continue;
                const bool first = glm::length(o.pts.front() - v) < 1e-6, last = glm::length(o.pts.back() - v) < 1e-6;
                if (!first && !last) continue;
                ++mouths;
                const glm::dvec2 in = glm::normalize((first ? o.pts[1] : o.pts[o.pts.size() - 2]) - v), n(-in.y, in.x);
                for (double d = r.width * 0.5 - 0.3; d < r.width * 0.5 + 2.0; d += 0.05)
                    for (double x = -o.width * 0.5 + 1.0; x < o.width * 0.5 - 1.0; x += 0.5) {
                        const glm::dvec2 p = v + in * d + n * x;
                        REQUIRE(meshes.covered(p, Material::Asphalt));
                        const float road = meshes.top;
                        ++points;
                        if (meshes.covered(p, Material::Ground)) CHECK(meshes.top < road);
                        if (meshes.covered(p, Material::Paving)) CHECK(meshes.top < road);
                    }
            }
        }
    }
    MESSAGE(mouths, " mouths, ", points, " points");
    CHECK(mouths >= 5);
}

TEST_CASE("road meshes: a sidewalk's uv x is metres from its kerb (paving.glsl)") {
    RoadMeshes& meshes = sharedMeshes();
    double widest = 0.0;
    for (const town::Road& r : meshes.plan.roads().roads) widest = std::max(widest, r.sidewalk);
    REQUIRE(widest > 1.0);
    int atKerb = 0, atEdge = 0, n = 0;
    for (int z = -3; z <= 2; ++z)
        for (int x = -3; x <= 2; ++x)
            for (const Vertex& v : meshes.cell({x, z}).v) {
                if (v.material != std::uint32_t(Material::Paving) || v.normal.y < 0.9f) continue;
                ++n;
                CHECK(v.uv.x > -1e-3f);
                CHECK(v.uv.x < 2.5 * widest);
                atKerb += v.uv.x < 1e-3f;
                atEdge += v.uv.x > 1.0f;
            }
    CHECK(n > 1000);
    CHECK(atKerb > n / 5);
    CHECK(atEdge > n / 5);
}

TEST_CASE("road meshes: a carriageway's uv x is metres across, junction pieces marked (asphalt.glsl)") {
    RoadMeshes& meshes = sharedMeshes();
    double widest = 0.0;
    for (const town::Road& r : meshes.plan.roads().roads) widest = std::max(widest, r.width);
    int lanes = 0, junctions = 0;
    for (int z = -3; z <= 2; ++z)
        for (int x = -3; x <= 2; ++x)
            for (const Vertex& v : meshes.cell({x, z}).v) {
                if (v.material != std::uint32_t(Material::Asphalt) || v.normal.y < 0.9f) continue;
                const bool junction = v.uv.x > roadparts::kJunctionUv - 200.0f;
                CHECK(std::abs(v.uv.x - (junction ? roadparts::kJunctionUv : 0.0f)) < (junction ? 60.0 : widest * 0.5 + 0.01));
                ++(junction ? junctions : lanes);
            }
    CHECK(lanes > 1000);
    CHECK(junctions > 100);
}

TEST_CASE("road meshes: a road ending on another leaves its far sidewalk whole (any angle)") {
    RoadMeshes& meshes = sharedMeshes();
    const auto& roads = meshes.plan.roads().roads;
    int cases = 0;
    for (const town::Road& o : roads) {
        if (cases >= 80) break;
        for (const bool front : {true, false}) {
            const std::size_t m = o.pts.size();
            const glm::dvec2 e = front ? o.pts.front() : o.pts.back();
            glm::dvec2 in = front ? o.pts[1] : o.pts[m - 2];                                           
            for (std::size_t k = 1; k < m && glm::length(in - e) < 4.0; ++k) in = front ? o.pts[k] : o.pts[m - 1 - k];
            for (const town::Road& r : roads) {
                if (&r == &o || r.sidewalk <= 0.0 || r.hood < 0) continue;
                for (std::size_t i = 1; i + 1 < r.pts.size(); ++i) {
                    if (glm::length(r.pts[i] - e) > 1e-6) continue;
                    bool lone = true;
                    const auto actual = meshes.plan.roadsNear(grid::cellAt(e.x, e.y), 40.0);
                    for (const auto& ref : actual.roads) {
                        const auto& x = *ref.road;
                        for (std::size_t k = 1; &x != &r && &x != &o && k < x.pts.size() && lone; ++k)
                            lone = town::segmentDistance(e, x.pts[k - 1], x.pts[k]) > 25.0;
                    }
                    if (!lone) continue;
                    const glm::dvec2 d = glm::normalize(r.pts[i + 1] - r.pts[i - 1]), n(-d.y, d.x);
                    const double side = glm::dot(in - e, n) > 0.0 ? -1.0 : 1.0;                
                    const glm::dvec2 p = e + n * (side * (r.width * 0.5 + r.sidewalk * 0.5));
                    const double ex = e.x, ez = e.y;
                    CAPTURE(ex);
                    CAPTURE(ez);
                    for (const double along : {-0.3, 0.3})                                 
                        CHECK(meshes.covered(p + d * along, Material::Paving));
                    ++cases;
                }
            }
        }
    }
    CHECK(cases > 20);
}

TEST_CASE("road meshes: a loose road end's round end has a bank down to the ground (else it floats)") {
    RoadMeshes& m = sharedMeshes();
    const std::vector<town::Road>& roads = m.plan.roads().roads;
    int checked = 0;
    for (std::size_t i = 0; i < roads.size() && checked < 12; ++i)
        for (const bool back : {false, true}) {
            const town::Road& r = roads[i];
            if ((back && r.deadEnd) || r.pts.size() < 2 || r.kind == town::RoadKind::Ring) continue;
            const glm::dvec2 e = back ? r.pts.back() : r.pts.front();
            const glm::dvec2 in = back ? r.pts[r.pts.size() - 2] : r.pts[1];
            bool junction = false;
            for (std::size_t j = 0; j < roads.size() && !junction; ++j)
                for (std::size_t k = 1; j != i && k < roads[j].pts.size() && !junction; ++k)
                    junction = town::segmentDistance(e, roads[j].pts[k - 1], roads[j].pts[k]) < 0.01;
            if (junction) continue;
            const glm::dvec2 p = e + glm::normalize(e - in) * (r.width * 0.5 + roadparts::kBank);
            const grid::CellCoord cell = grid::cellAt(e.x, e.y);
            const glm::dvec2 o = grid::cellOrigin(cell);
            bool foot = false;
            for (const Vertex& v : m.cell({cell.x, cell.z}).v)
                foot = foot || (v.material == std::uint32_t(Material::Ground) &&
                                glm::length(o + glm::dvec2(v.pos.x, v.pos.z) - p) < 1.5 &&
                                std::abs(v.pos.y - m.plan.island().ground(p)) < 0.3);
            CHECK_MESSAGE(foot, "loose end at ", e.x, " ", e.y);
            ++checked;
        }
    CHECK(checked >= 10);
}
