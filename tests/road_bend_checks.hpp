#pragma once

#include "gen/road_bend.hpp"
#include "gen/signs.hpp"
#include "road_mesh_samples.hpp"

#include <doctest.h>
#include <set>

namespace road_mesh_test {

inline void checkRoadBends() {
    SUBCASE("road meshes: clipped outside bends have asphalt and continuous earth down to grade") {
        using namespace gen::roadparts;
        // Force a high fill and inspect both handednesses and a very short link.
        terrain::Island hill(42), valley(42);
        hill.setGroundProfile([](std::uint64_t, glm::dvec2) { return 20.; });
        valley.setGroundProfile([](std::uint64_t, glm::dvec2) { return 4.; });
        for (double hand : {-1., 1.}) for (double span : {.14, 60.}) {
            town::RoadNet net;
            const glm::dvec2 p(128, 128);
            net.roads.push_back({town::RoadKind::Arterial, 8., 0., -1, false,
                                 {{68., 128.}, p, p + span * glm::dvec2(-.6, .8 * hand)}});
            town::gradeRoads(net, hill);
            const auto& road = net.roads[0];
            std::vector<Vertex> mesh;
            Ctx c{valley, {0, 0}, {}, 0, MeshBuilder(mesh)};
            bendPavement(c, road, 1, 60., liftOf(road.kind), {}, {});
            const double radius = 4. * std::hypot(1., halfTurn(road, 1));
            std::set<std::pair<float, float>> rim, bank;
            int feet = 0;
            for (const auto& v : mesh) {
                const glm::dvec2 q(v.pos.x, v.pos.z);
                const auto distance = glm::distance(p, q);
                if (v.material == unsigned(Material::Asphalt)) {
                    CHECK(v.normal.y > .99f);
                    if (distance < .001) continue;
                    CHECK(distance == doctest::Approx(radius).epsilon(1e-5));
                    rim.emplace(v.pos.x, v.pos.z);
                } else if (v.material == unsigned(Material::Ground)) {
                    CHECK(v.normal.y > 0.f);
                    if (v.pos.y > 20.f) bank.emplace(v.pos.x, v.pos.z);
                    else {
                        CHECK(v.pos.y < 4.f);
                        CHECK(distance > radius + 1.);
                        ++feet;
                    }
                }
            }
            REQUIRE(rim.size() >= 3);
            CHECK(rim == bank);
            CHECK(feet > 1);
        }
    }

    SUBCASE("road meshes: a road ending on a through highway has no disc, a suppressed bulb has a bank") {
        using namespace gen::roadparts;
        terrain::Island land(42);
        town::RoadNet net;
        net.roads.push_back({town::RoadKind::Street, 8., 0., 0, true, {{80., 30.}, {80., 90.}}});
        net.roads.push_back({town::RoadKind::Highway, 24., 0., -1, false, {{20., 90.}, {80., 90.}, {170., 90.}}});
        auto& branch = net.roads[0];
        Near near;
        near.net = &net;
        near.roads = {&branch, &net.roads[1]};
        std::vector<Vertex> mesh;
        Ctx c{land, {0, 0}, {}, 0, MeshBuilder(mesh)};
        near.collectBulbs();
        CHECK(roadEnd(c, near, branch, 1) == EndCap::None);
        CHECK(mesh.empty());
        CHECK(highwayCovers(near, branch, {80., 84.}));
        CHECK_FALSE(highwayCovers(near, branch, {15., 90.}));
        auto& deck = net.viaducts.emplace_back();
        deck.road = 1, deck.s0 = 5., deck.s1 = 130.;
        CHECK_FALSE(highwayCovers(near, branch, {80., 84.}));
        deck.road = 0;
        near.collectBulbs();
        CHECK_FALSE(near.hasBulb(&branch));
        net.viaducts.clear();
        branch.pts.back().y = 73.;
        near.collectBulbs();
        CHECK_FALSE(near.hasBulb(&branch));
        CHECK(roadEnd(c, near, branch, 1) == EndCap::Loose);
    }

    SUBCASE("road meshes: a highway grade stops at its end before the next junction") {
        using namespace gen::roadparts;
        terrain::Island land(42);
        land.setGroundProfile([](std::uint64_t, glm::dvec2 p) { return 20. + .07 * p.x; });
        for (bool reverse : {false, true}) {
            town::RoadNet net;
            net.roads.push_back({town::RoadKind::Highway, 24., 0., -1, false, {{80., 90.}, {170., 90.}}});
            net.roads.push_back({town::RoadKind::Arterial, 8., 0., -1, false, {{72., 40.}, {72., 140.}}});
            auto& highway = net.roads.front();
            if (reverse) std::reverse(highway.pts.begin(), highway.pts.end());
            town::gradeRoads(net, land);
            StreetSurface both(net, {}), crossing(net, {});
            both.add(highway);
            both.add(net.roads.back());
            crossing.add(net.roads.back());
            for (double x : {70., 72., 74.}) {
                const glm::dvec2 p(x, 90.);
                CHECK(both.height(p, 20., 0., 0.) == doctest::Approx(crossing.height(p, 20., 0., 0.)));
            }
        }
    }

    SUBCASE("road meshes: the elevated rim of a junction cap closes to the terrain") {
        using namespace gen::roadparts;
        terrain::Island hill(42), valley(42);
        hill.setGroundProfile([](std::uint64_t, glm::dvec2) { return 20.; });
        valley.setGroundProfile([](std::uint64_t, glm::dvec2) { return 4.; });
        town::RoadNet net;
        net.roads.push_back({town::RoadKind::Arterial, 8., 0., -1, false, {{80., 30.}, {80., 90.}}});
        town::gradeRoads(net, hill);
        const auto& road = net.roads[0];
        std::vector<Vertex> mesh;
        Ctx c{valley, {0, 0}, {}, 0, MeshBuilder(mesh)};
        disc(c, road.pts.back(), 4., liftOf(road.kind), road, 60., {});
        std::set<std::pair<float, float>> rim, feet;
        for (const auto& v : mesh) {
            if (glm::distance(glm::dvec2(v.pos.x, v.pos.z), road.pts.back()) < 3.9) continue;
            if (v.pos.y > 20.f) rim.emplace(v.pos.x, v.pos.z);
            if (v.pos.y < 4.f) feet.emplace(v.pos.x, v.pos.z);
        }
        CHECK(rim.size() == 12);
        CHECK(feet == rim);
    }

    SUBCASE("road meshes: a two-part hairpin joins its outer banks exactly once") {
        using namespace gen::roadparts;
        terrain::Island land(42);
        town::RoadNet net;
        for (double y : {82., 112.})
            net.roads.push_back({town::RoadKind::Arterial, 8., 0., -1, false, {{50., y}, {130., 100.}}});
        Near near;
        near.net = &net;
        near.roads = {&net.roads[0], &net.roads[1]};
        std::vector<Vertex> mesh;
        Ctx c{land, {0, 0}, {}, 0, MeshBuilder(mesh)};
        CHECK(roadEnd(c, near, net.roads[0], 1) == EndCap::None);
        const auto count = mesh.size();
        CHECK(roadEnd(c, near, net.roads[1], 1) == EndCap::None);
        REQUIRE(mesh.size() == count);
        CHECK(std::any_of(mesh.begin(), mesh.end(), [](const auto& vertex) {
            return vertex.material == unsigned(Material::Ground) && vertex.pos.x > 135.f;
        }));
    }

    SUBCASE("road meshes: the return lane at a hairpin stays clear of banks, stray lines and sign posts") {
        const glm::dvec2 p(-38690.574260, -6706.201185);
        const auto before = p + glm::dvec2(-108.14548, 154.35577), after = p + glm::dvec2(-.47818, 16.05854);
        const auto last = after + glm::dvec2(1.13870, 16.02525);
        town::Road road{town::RoadKind::Arterial, 8., 0., -1, false, {before, p, after, last}};
        const auto a = glm::normalize(p - before), b = glm::normalize(after - p);
        const double inside = gen::roadparts::halfTurn(road, 1, true);
        const auto in = glm::dvec2(-a.y, a.x) - inside * a;
        const auto out = glm::dvec2(-b.y, b.x) + inside * b;
        CHECK(glm::distance(in, out) < 1e-6);
        CHECK(std::abs(inside) * 4. < glm::distance(p, after));
        const auto& plan = plan42();
        for (const auto& sign : gen::signSpots(plan, grid::cellAt(p.x, p.y))) {
            CHECK(town::segmentDistance(sign.pos, p, after) > 4.);
            CHECK(town::segmentDistance(sign.pos, before, p) > 4.);
        }
    }

    SUBCASE("road meshes: a very short chord on a high bridge leaves no gap in the asphalt") {
        // The two pins are only 13 cm apart on this bridge approach.
        RoadMeshes mesh{planOf(7), false, {}};
        const glm::dvec2 node(30999.563, -28931.934);
        const auto a = glm::normalize(glm::dvec2(18.34874, -29.96183));
        const auto b = glm::normalize(glm::dvec2(.1193, -.04008));
        const auto section = (a + b) / (1. + glm::dot(a, b));
        for (double offset = -3.9; offset < 4.; offset += .2) {
            const auto p = node + offset * section;
            CHECK(mesh.covered(p, Material::Asphalt));
            CHECK(mesh.top > mesh.plan.island().ground(p) + 10.);
        }
    }

    SUBCASE("motorway: snapped oblique crossings and a hairpin retain full lane width without folding") {
        using Point = glm::dvec2;
        // Short connector shapes observed on seeds 7 and 50, relative to their first bend.
        for (const auto& path : std::vector<std::vector<Point>>{
                 {{7.65, 108.04}, {4.68, 66.11}, {0., 0.}, {8.79, -.79}, {59.34, -6.75}},
                 {{42.37, -25.41}, {0., 0.}, {5.62, 4.83}, {205.39, 184.66}},
                 {{3.33, 32.64}, {0., 0.}, {2.21, -2.96}, {1.18, -251.22}},
                 {{67.51, 55.35}, {0., 0.}, {5.64, 1.90}, {43.11, 14.48}},
                 {{0., 100.}, {0., 0.}, {.4, .01}, {.8, .01}, {50., 0.}}}) {
            town::Road road{town::RoadKind::Highway, town::kHighwayWidth, 0., -1, false, path};
            for (std::size_t i = 1; i < path.size(); ++i) {
                const auto d = path[i] - path[i - 1], side = glm::normalize(Point(-d.y, d.x));
                const auto a = town::motorwaySection(road, i - 1, nullptr, true);
                const auto b = town::motorwaySection(road, i);
                CHECK(glm::dot(a, side) > .999);
                CHECK(glm::dot(b, side) > .999);
                CHECK(road.width * .5 * std::abs(glm::dot(b - a, glm::normalize(d))) < glm::length(d));
            }
        }
    }
}

}
