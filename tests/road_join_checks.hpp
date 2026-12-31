#pragma once

#include "gen/road_bend.hpp"
#include "gen/junction_layout.hpp"

#include <doctest.h>

namespace road_mesh_test {

inline void checkRoadJoins() {
    using namespace gen::roadparts;
    using Point = glm::dvec2;
    constexpr auto arterial = town::RoadKind::Arterial;
    const Point node(128., 128.);
    terrain::Island hill(42), valley(42);
    hill.setGroundProfile([](std::uint64_t, Point) { return 20.; });
    valley.setGroundProfile([](std::uint64_t, Point) { return 4.; });

    const auto generate = [&](std::vector<town::Road> roads, int lod) {
        town::RoadNet net;
        net.roads = std::move(roads);
        town::gradeRoads(net, hill);
        Near near;
        near.net = &net;
        for (const auto& road : net.roads) near.roads.push_back(&road);
        std::vector<Vertex> mesh;
        Ctx c{valley, {0, 0}, {}, lod, MeshBuilder(mesh)};
        WalkClearance clip;
        JunctionLayout layout;
        c.markings = false;
        c.clearance = &clip;
        c.crests = &layout.crests;
        for (const auto& road : net.roads) {
            const auto first = mesh.size(), strip = clip.strips.size();
            addPolyline(c, near, road, {});
            layout.ranges.push_back({&road, first, mesh.size(), strip, clip.strips.size()});
        }
        layout.build(c, near, {});
        clip.apply(mesh, 0);
        return mesh;
    };
    const auto covers = [&](const std::vector<Vertex>& mesh, Point offset, Material mat = Material::Asphalt) {
        const auto cross = [](Point a, Point b) { return a.x*b.y - a.y*b.x; };
        for (std::size_t k = 0; k < mesh.size(); k += 3) {
            if (mesh[k].material != unsigned(mat) || mesh[k].normal.y <= 0.) continue;
            const auto at = [&](auto i) { return Point(mesh[i].pos.x, mesh[i].pos.z); };
            const auto a = at(k), b = at(k+1), d = at(k+2), p = node + offset;
            constexpr double epsilon = 1.e-8;
            if (cross(b-a, p-a) <= epsilon && cross(d-b, p-b) <= epsilon && cross(a-d, p-d) <= epsilon)
                return true;
        }
        return false;
    };

    SUBCASE("the outer edges of two perpendicular approaches meet at full width") {
        for (double hand : {-1., 1.}) for (double turn : {85., 90., 95.}) {
            const auto a = glm::radians(turn);
            const Point heading(std::cos(a), hand*std::sin(a));
            const Point corner((6.-4.*std::cos(a))/std::sin(a), -hand*4.);
            for (int lod : {0, 1, 2}) {
                CAPTURE(hand);
                CAPTURE(turn);
                CAPTURE(lod);
                const auto mesh = generate({{arterial, 8., 0., -1, false, {{64., 128.}, node}},
                                            {arterial, 12., 0., -1, false, {node, node+heading*64.}}}, lod);
                CHECK(covers(mesh, corner*.98));
                if (lod < 2) for (double dx : {-.02, 0., .02})
                    CHECK(covers(mesh, corner*1.08+Point(dx, 0.), Material::Ground));
            }
        }
    }

    SUBCASE("a taper moves both shoulders and returns to the narrow width within two stations") {
        for (bool reverse : {false, true}) for (int lod : {0, 1, 2}) {
            CAPTURE(reverse);
            CAPTURE(lod);
            std::vector<town::Road> roads{{arterial, 8., 0., -1, false, {{64., 128.}, node}},
                                          {arterial, 16., 0., -1, false, {node, {192., 128.}}}};
            if (reverse) {
                for (auto& road : roads) std::reverse(road.pts.begin(), road.pts.end());
                std::reverse(roads.begin(), roads.end());
            }
            const auto mesh = generate(std::move(roads), lod);
            for (double hand : {-1., 1.}) {
                CHECK(covers(mesh, {-.2, hand*7.9}));
                CHECK(covers(mesh, {-4., hand*6.9}));
                CHECK_FALSE(covers(mesh, {-4., hand*7.1}));
                CHECK_FALSE(covers(mesh, {-18., hand*4.2}));
                if (lod < 2) CHECK(covers(mesh, {-4., hand*7.5}, Material::Ground));
            }
        }
    }

    SUBCASE("a wide branch leaves the opposite embankment closed and its own mouth clear") {
        const auto mesh = generate({{arterial, 8., 0., -1, false, {{64., 128.}, node, {192., 128.}}},
                                    {arterial, 16., 0., -1, false, {node, {128., 192.}}}}, 0);
        const auto wall = [&](float z) {
            for (std::size_t k = 0; k < mesh.size(); k += 3) {
                const auto a = mesh[k].pos, b = mesh[k+1].pos, c = mesh[k+2].pos;
                if (a.z != z || b.z != z || c.z != z) continue;
                if (std::min({a.x,b.x,c.x}) < 129.5f && std::max({a.x,b.x,c.x}) > 129.5f &&
                    std::min({a.y,b.y,c.y}) < 4.f && std::max({a.y,b.y,c.y}) > 20.f) return true;
            }
            return false;
        };
        CHECK(wall(124.f));
        CHECK_FALSE(wall(132.f));
        CHECK(covers(mesh, {1.5, -4.5}, Material::Ground));
        CHECK_FALSE(covers(mesh, {1.5, 4.5}, Material::Ground));
    }
}

}
