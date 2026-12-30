#include "gen/colliders.hpp"
#include "gen/railway.hpp"
#include "gen/vegetation.hpp"
#include "mesh_checks.hpp"
#include "physics.hpp"
#include "railway_curve.hpp"
#include "shared_plan.hpp"
#include "bridge_approaches.hpp"
#include "express_crossings.hpp"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>

TEST_CASE("railway: a closed, graded loop round the mainland with stations, bridged over roads and water") {
    for (const std::uint64_t seed : {42ull, 7ull}) {
        CAPTURE(seed);
        const auto t0 = std::chrono::steady_clock::now();
        const town::Plan& plan = planOf(seed);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const town::Railway& rail = plan.railway();
        REQUIRE_FALSE(rail.empty());
        const std::size_t n = rail.pts.size();
        double steepest = 0.0, bridged = 0.0, sharpest = 1e9;
        int low = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t j = rail.next(i);
            CHECK(glm::length(rail.pts[j] - rail.pts[i]) == doctest::Approx(rail.step).epsilon(0.05));
            steepest = std::max(steepest, std::abs(double(rail.height[j] - rail.height[i])) / rail.step);
            bridged += rail.bridge[i] ? rail.step : 0.0;
            if (!rail.bridge[i] && !rail.tunnel[i] && std::abs(float(plan.island().ground(rail.pts[i])) - (rail.height[i] - float(town::kRailFloor))) > 0.05f &&
                plan.island().ground(rail.pts[i]) > rail.height[i] - town::kRailFloor) ++low;                         
                                                       
            const glm::dvec2 a = rail.at(double(i) * rail.step - 100.0), b = rail.pts[i], c = rail.at(double(i) * rail.step + 100.0);
            const double turn = std::acos(std::clamp(glm::dot(glm::normalize(b - a), glm::normalize(c - b)), -1.0, 1.0));
            if (turn > 1e-6) sharpest = std::min(sharpest, 100.0 / turn);
        }
        MESSAGE("seed " << seed << ": plan " << secs << " s, line " << rail.length() / 1000.0 << " km, " << rail.stations.size()
                        << " stations, bridges " << bridged / 1000.0 << " km, steepest " << steepest * 100.0 << " %, sharpest radius "
                        << sharpest << " m");
        CHECK(rail.length() > 60000.0);
        CHECK(steepest < town::kRailGrade + 0.006);
        CHECK(low == 0);
        CHECK(bridged < 0.3 * rail.length());
        REQUIRE(rail.stations.size() >= 3);
        CHECK(std::any_of(rail.stations.begin(), rail.stations.end(), [](const town::RailStation& s) { return s.town == 0; }));
        for (std::size_t k = 0; k < rail.stations.size(); ++k) {
            const town::RailStation& st = rail.stations[k];
            float lo = 1e9f, hi = -1e9f;
            for (double s = st.s - town::kPlatform * 0.5; s <= st.s + town::kPlatform * 0.5; s += rail.step) {
                lo = std::min(lo, float(rail.heightAt(s))), hi = std::max(hi, float(rail.heightAt(s)));
            }
            CHECK(hi - lo < 0.3f);                              
            if (k > 0) CHECK(st.s - rail.stations[k - 1].s > 1500.0);
        }
                                                     
        int crossings = 0, under = 0;
        for (std::size_t r = 0; r < plan.roads().roads.size(); ++r) {
            const town::Road& road = plan.roads().roads[r];
            for (std::size_t k = 1; k < road.pts.size(); ++k)
                for (double f = 0.0; f < 1.0; f += 2.0 / std::max(2.0, glm::length(road.pts[k] - road.pts[k - 1]))) {
                    const glm::dvec2 p = glm::mix(road.pts[k - 1], road.pts[k], f);
                    const double s = rail.arcNear(p, 1.0);
                    if (s < 0.0) continue;
                    ++crossings;
                    if (rail.heightAt(s) < town::surfaceHeight(plan.island(), plan.roads(), int(r), p) + town::kRailClear - 0.6 || !rail.bridgeAt(s))
                        ++under;
                }
        }
        MESSAGE("road crossings sampled " << crossings << ", too low or unbridged " << under);
        CHECK(under == 0);
    }
}

TEST_CASE("tickets: an arrival lies on each platform in front of its machine") {
    const auto& plan = planOf(42);
    const auto& rail = plan.railway();
    const int main = rail.mainStation(plan.towns());
    REQUIRE(main >= 0);
    const auto& stop = rail.stations[std::size_t(main)];
    for (const int side : {-1, 1}) {
        const auto p = rail.platform(stop, side);
        CHECK(glm::distance(p.arrival, p.machine) > 1.0);
        CHECK(glm::distance(p.arrival, p.machine) < 2.0);
        CHECK(p.arrival.y == p.machine.y);
        phys::World world;
        const auto cell = grid::cellAt(p.arrival.x, p.arrival.z);
        for (int dx = -1; dx <= 1; ++dx)
            for (int dz = -1; dz <= 1; ++dz)
                world.addStatic(gen::cellColliders(plan, {cell.x + dx, cell.z + dz}));
        world.step();
        const float y = world.groundBelow(float(p.arrival.x), float(p.arrival.z), float(p.arrival.y + 0.3), float(p.arrival.y - 0.3));
        CHECK(y >= p.arrival.y - 0.03);                                         
        CHECK(y <= p.arrival.y + 0.2);
    }
}

TEST_CASE("railway curves: smooth a tight bend without moving remote track") {
    std::vector<glm::dvec2> points;
    constexpr int n = 1200;
    constexpr double pi = 3.14159265358979323846;
    for (int i = 0; i < n; ++i) {
        const double a = 2.0 * pi * i / n;
        points.push_back(glm::dvec2(std::cos(a), std::sin(a)) * 2000.0);
    }
    points[0].x -= 100.0;
    const auto original = points;
    const auto minimumRadius = [](const auto& line) {
        double radius = 1e9;
        for (std::size_t i = 0; i < line.size(); ++i) {
            const auto a = line[i] - line[(i + line.size() - 1) % line.size()];
            const auto b = line[(i + 1) % line.size()] - line[i];
            const double turn = std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0, 1.0));
            radius = std::min(radius, std::min(glm::length(a), glm::length(b)) / std::max(turn, 1e-9));
        }
        return radius;
    };
    const double before = minimumRadius(points);
    town::rail_detail::smoothTightCurves(points, 2.0 * pi * 2000.0 / n);
    CHECK(minimumRadius(points) > before * 2.0);
    for (std::size_t i = 0; i < points.size(); ++i) {
        CHECK(std::isfinite(points[i].x));
        CHECK(std::isfinite(points[i].y));
        if (i > n / 3 && i < 2 * n / 3) CHECK(points[i] == original[i]);
    }
    std::vector<glm::dvec2> shortLine{{0.0, 0.0}, {10.0, 0.0}};
    const auto saved = shortLine;
    town::rail_detail::smoothTightCurves(shortLine, 10.0);
    CHECK(shortLine == saved);
}

namespace {

grid::CellCoord railCell(const town::Railway& rail, std::size_t i) {
    return grid::cellAt(rail.pts[i].x, rail.pts[i].y);
}

// Inspect the actual triangles at the joint. Every directed edge in the
// section must have exactly one reversed edge, even across a cell boundary.
void checkAbutment(const town::Plan& plan, std::size_t i, int lod, int nextLod, bool collide) {
    const auto& rail = plan.railway();
    const auto prev = (i + rail.pts.size() - 1) % rail.pts.size();
    const auto n = rail.normalAt(i);
    const glm::dvec2 forward(n.y, -n.x);
    const float sign = rail.bridge[i] ? 1.f : -1.f;
    struct Edge { glm::vec2 a, b; };
    std::vector<Edge> edges;
    float wall = 0.f, caps = 0.f;
    const auto collect = [&](grid::CellCoord cell, int level) {
        const auto origin = grid::cellOrigin(cell) - rail.pts[i];
        const auto section = [&](const Vertex& v) {
            const auto p = origin + glm::dvec2(v.pos.x, v.pos.z);
            return glm::vec3(glm::dot(n, p), v.pos.y - rail.height[i], glm::dot(forward, p));
        };
        std::vector<Vertex> mesh;
        gen::addRailway(mesh, plan, cell, level, collide);
        mesh_checks::forEachTriangle(mesh, [&](const Vertex& a, const Vertex& b, const Vertex& c) {
            const Material material = Material(a.material);
            if (material != Material::Concrete && material != Material::Ground && material != Material::Rock) return;
            const auto x = section(a), y = section(b), z = section(c);
            const float top = std::max({x.y, y.y, z.y});
            const auto inPlane = [material](glm::vec3 p) {
                if (std::abs(p.z) >= .001f) return false;
                // Ignore sleepers and ballast. Test the height at the joint
                // itself, since the opposite tip of a triangle can be uphill.
                return std::abs(p.x) >= 6.f || (material != Material::Rock && p.y < -.79f);
            };
            const auto edge = [&](glm::vec3 p, glm::vec3 q) {
                if (inPlane(p) && inPlane(q)) edges.push_back({glm::vec2(p), glm::vec2(q)});
            };
            edge(x, y); edge(y, z); edge(z, x);
            if (!inPlane(x) || !inPlane(y) || !inPlane(z)) return;
            const auto area = mesh_checks::triCross(a, b, c) * .5f;
            const float facing = sign * float(glm::dot(forward, glm::dvec2(area.x, area.z)));
            if (top > -.79f) {
                CHECK(facing < 0.f);
                caps -= facing;
            } else {
                CHECK(facing > 0.f);
                wall += facing;
            }
        });
    };
    collect(railCell(rail, prev), lod);
    if (railCell(rail, prev) != railCell(rail, i)) collect(railCell(rail, i), nextLod);
    CHECK(wall > 20.f);
    CHECK(caps == doctest::Approx(.5f).epsilon(.001));
    REQUIRE(!edges.empty());
    const auto reverseCount = [&](const Edge& e) {
        return std::count_if(edges.begin(), edges.end(), [&](const Edge& f) {
            return glm::distance(e.a, f.b) < .001f && glm::distance(e.b, f.a) < .001f;
        });
    };
    for (const auto& e : edges) {
        INFO("edge " << e.a.x << ", " << e.a.y << " to " << e.b.x << ", " << e.b.y);
        CHECK(reverseCount(e) == 1);
    }
}

}

TEST_CASE("railway: both sloping abutments seal deck, bank underside and parapets across LODs") {
    const auto& plan = plan42();
    const auto& rail = plan.railway();
    bool entrance = false, exit = false, mixed = false;
    for (std::size_t i = 0; i < rail.pts.size(); ++i) {
        const auto prev = (i + rail.pts.size() - 1) % rail.pts.size();
        if (bool(rail.bridge[prev]) == bool(rail.bridge[i])) continue;
        if (rail.tunnel[prev] || rail.tunnel[i] || rail.tunnel[rail.next(i)]) continue;
        if (std::abs(rail.height[prev] - rail.height[rail.next(i)]) < .02f) continue;
        if (rail.height[i] - rail.ground[i] < 4.f) continue;
        const bool boundary = railCell(rail, prev) != railCell(rail, i);
        bool& checked = rail.bridge[i] ? entrance : exit;
        if (checked && (!boundary || mixed)) continue;
        CAPTURE(i);
        CAPTURE(boundary);
        for (const int lod : {0, 1, 2}) {
            CAPTURE(lod);
            checkAbutment(plan, i, lod, lod, false);
        }
        checkAbutment(plan, i, 0, 0, true);
        if (boundary) {
            checkAbutment(plan, i, 0, 2, false);
            checkAbutment(plan, i, 2, 0, false);
            mixed = true;
        }
        checked = true;
        if (entrance && exit && mixed) break;
    }
    CHECK(entrance);
    CHECK(exit);
    CHECK(mixed);
}

TEST_CASE("railway: a graded pier is closed beneath the footing and seated inside the deck at every LOD") {
    const auto& plan = plan42();
    const auto& rail = plan.railway();
    for (std::size_t i = 2; i < rail.pts.size(); i += 2) {
        if (rail.bridge[i - 1] != 1 || rail.bridge[i] != 1 || rail.tunnel[i]) continue;
        if (rail.height[i] - rail.ground[i] < 6.f) continue;
        if (std::abs(rail.height[i - 1] - rail.height[rail.next(i)]) < .1f) continue;
        const auto cell = railCell(rail, i);
        const auto centre = rail.pts[i] - grid::cellOrigin(cell);
        const auto pier = [&](int lod, bool collide) {
            std::vector<Vertex> mesh, support;
            gen::addRailway(mesh, plan, cell, lod, collide);
            for (const auto& v : mesh)
                if (Material(v.material) == Material::Concrete && v.pos.y < rail.height[i] - 2.5f &&
                    glm::distance(centre, glm::dvec2(v.pos.x, v.pos.z)) < 3.5)
                    support.push_back(v);
            return support;
        };
        if (pier(2, false).empty()) continue; // Reserved for a late road layout.
        CAPTURE(i);
        for (const int lod : {0, 1, 2, 3}) {
            CAPTURE(lod);
            const auto support = pier(lod % 3, lod == 3);
            mesh_checks::checkValid(support);
            CHECK(glm::length(mesh_checks::netArea(support)) < .01f);
            float top = -1.e6f, base = 1.e6f;
            for (const auto& v : support) {
                top = std::max(top, v.pos.y);
                base = std::min(base, v.pos.y);
            }
            CHECK(top > rail.height[i] - 3.f + .12f);
            CHECK(base < plan.island().ground(rail.pts[i]));
            mesh_checks::checkOutward(support, {float(centre.x), (top + base) * .5f, float(centre.y)});
            CHECK(std::any_of(support.begin(), support.end(), [](const auto& v) { return v.normal.y < -.9f; }));
            CHECK(std::any_of(support.begin(), support.end(), [](const auto& v) { return v.normal.y > .9f; }));
        }
        return;
    }
    FAIL("no sloping overpass pier exercised");
}

TEST_CASE("tickets: raised station platforms have closed ends and undersides clear of the underpass") {
    const auto& plan = plan42();
    const auto& rail = plan.railway();
    REQUIRE(!rail.stations.empty());
    const int half = int(town::kPlatform * .5 / rail.step);
    const auto sample = [&](const town::RailStation& stop, int offset) {
        const auto mid = std::lround(stop.s / rail.step);
        return std::size_t(mid + offset + long(rail.pts.size())) % rail.pts.size();
    };
    // Exercise a bridge station whenever this seed has one.
    const auto* station = &rail.stations.front();
    for (const auto& stop : rail.stations)
        for (int k = -half; k < half; ++k)
            if (rail.bridge[sample(stop, k)]) station = &stop;
    const auto origin = rail.pts[sample(*station, 0)];
    struct Corner { glm::dvec2 at; float minY; };
    std::vector<Corner> corners;
    std::vector<grid::CellCoord> cells;
    for (int k = -half; k <= half; ++k) {
        const auto i = sample(*station, k);
        const auto cell = railCell(rail, i);
        if (k < half && std::find(cells.begin(), cells.end(), cell) == cells.end()) cells.push_back(cell);
        const bool over = rail.bridge[i] || rail.bridge[sample(*station, k - 1)];
        for (double d : {-town::kPlatformOut, -town::kPlatformIn, town::kPlatformIn, town::kPlatformOut})
            corners.push_back({rail.pts[i] + rail.normalAt(i) * d - origin, over ? rail.height[i] - 1.f : -1.e6f});
    }
    for (int mode : {0, 1, 2, 3}) {
        CAPTURE(mode);
        std::vector<Vertex> shell;
        for (const auto& cell : cells) {
            std::vector<Vertex> mesh;
            gen::addRailway(mesh, plan, cell, mode % 3, mode == 3);
            const auto offset = grid::cellOrigin(cell) - origin;
            for (auto v : mesh) {
                if (Material(v.material) != Material::Concrete && Material(v.material) != Material::Paving) continue;
                const auto p = offset + glm::dvec2(v.pos.x, v.pos.z);
                for (const auto& corner : corners) {
                    if (glm::distance(p, corner.at) >= .001) continue;
                    CHECK(v.pos.y >= corner.minY);
                    v.pos = glm::vec3(p.x, v.pos.y, p.y);
                    shell.push_back(v);
                    break;
                }
            }
        }
        mesh_checks::checkValid(shell);
        CHECK(glm::length(mesh_checks::netArea(shell)) < .01f);
        CHECK(mesh_checks::volume(shell) > 0.f);
        // Even two equally sized missing end faces would cancel in netArea.
        const auto after = [](std::size_t k) { return k % 3 == 2 ? k - 2 : k + 1; };
        for (std::size_t i = 0; i < shell.size(); ++i) {
            int matches = 0;
            for (std::size_t j = 0; j < shell.size(); ++j)
                if (glm::distance(shell[i].pos, shell[after(j)].pos) < .001f &&
                    glm::distance(shell[after(i)].pos, shell[j].pos) < .001f) ++matches;
            CHECK(matches == 1);
        }
    }
}

TEST_CASE("railway: street tree crowns leave a clear corridor at city bridges") {
    const auto& plan=plan42();
    const auto& rail=plan.railway();
    int cells=0, trees=0;
    for (std::size_t k=0;k<rail.pts.size() && cells<12;k+=7) {
        const auto p=rail.pts[k];
        if (!rail.bridge[k] || glm::length(p)>12000.) continue;
        const auto cell=grid::cellAt(p.x,p.y);
        const auto origin=grid::cellOrigin(cell);
        const auto plants=gen::plantCell(plan,cell,1);
        for (const auto& g:plants.groups) if (gen::hasImpostor(g.model))
            for (std::uint32_t j=g.first;j<g.first+g.count;++j) {
                const auto& x=plants.data[j].pos;
                CHECK_FALSE(plan.nearRail(origin+glm::dvec2(x.x,x.z),5.));
                ++trees;
            }
        ++cells;
    }
    CHECK(cells>0);
    CHECK(trees>0);
}
