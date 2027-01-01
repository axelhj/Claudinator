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
        if (lod<2) addCorners(c,near);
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

    SUBCASE("a single road keeps pavement outside a right-angle bend, including the distant mesh") {
        for (double hand : {-1., 1.}) for (double turn : {85., 90., 95.}) {
            const auto a=glm::radians(turn);
            const Point heading(std::cos(a),hand*std::sin(a));
            const double stretch=std::min(std::sqrt(2.),1./std::cos(.5*a));
            const Point corner=Point(std::sin(.5*a),-hand*std::cos(.5*a))*stretch;
            for (double sidewalk : {0.,2.}) for (int lod : {0,1,2}) {
                CAPTURE(hand);
                CAPTURE(turn);
                CAPTURE(lod);
                CAPTURE(sidewalk);
                const auto mesh=generate({{arterial,8.,sidewalk,sidewalk>0. ? 0 : -1,false,
                                           {{64.,128.},node,node+heading*64.}}},lod);
                for (double radius:{2.2,3.2,3.9}) CHECK(covers(mesh,corner*radius));
                CHECK_FALSE(covers(mesh,corner*5.));
                if (sidewalk>0. && lod<2) CHECK(covers(mesh,corner*5.,Material::Paving));
            }
        }
    }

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

    SUBCASE("two streets with sidewalks meet across the outer arc at all distances") {
        for (double hand : {-1.,1.}) for (int hood : {-1,0}) for (int lod : {0,1,2}) {
            CAPTURE(hand);
            CAPTURE(hood);
            CAPTURE(lod);
            const auto mesh=generate({{arterial,8.,2.,hood,false,{{64.,128.},node}},
                                      {arterial,12.,2.,hood,false,{node,node+Point(0.,hand*64.)}}},lod);
            const Point diagonal=glm::normalize(Point(1.,-hand));
            for (double radius:{.75,2.1,3.8,4.7}) CHECK(covers(mesh,diagonal*radius));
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

    SUBCASE("a motorway drops a lane over several chords and closes both banks at the avenue") {
        for (double sidewalk : {0.,2.5}) for (bool reverse : {false,true}) for (int lod : {0,1,2}) {
            CAPTURE(sidewalk);
            CAPTURE(reverse);
            CAPTURE(lod);
            std::vector<town::Road> roads{
                {arterial,15.,sidewalk,-1,false,{{64.,128.},node}},
                {town::RoadKind::Highway,24.,0.,-1,false,{node,{160.,128.},{184.,128.},{240.,128.},{400.,128.}}}
            };
            if (reverse) {
                for (auto& road:roads) std::reverse(road.pts.begin(),road.pts.end());
                std::reverse(roads.begin(),roads.end());
            }
            const auto mesh=generate(std::move(roads),lod);
            const double half=7.5+sidewalk;
            for (double hand:{-1.,1.}) {
                CAPTURE(hand);
                CHECK(covers(mesh,{-1.,hand*7.4}));
                CHECK_FALSE(covers(mesh,{-1.,hand*7.6}));
                if (sidewalk>0.) CHECK(covers(mesh,{-1.,hand*9.8},Material::Paving));
                const auto edge=[&](double along,double width) {
                    CAPTURE(along);
                    CHECK(covers(mesh,{along,hand*(width-.05)}));
                    CHECK_FALSE(covers(mesh,{along,hand*(width+.05)}));
                };
                edge(.1,half);
                edge(56.,.5*(half+12.));
                edge(112.,12.);
                if (lod==2) continue;
                // The sloped bank and vertical road skirt leave a triangle
                // visible from the narrow road. Check its winding as well.
                bool closed=false;
                for (std::size_t k=0;k<mesh.size();k+=3) {
                    if (mesh[k].material!=unsigned(Material::Ground)) continue;
                    const auto a=mesh[k].pos,b=mesh[k+1].pos,c=mesh[k+2].pos;
                    if (a.x!=node.x || b.x!=node.x || c.x!=node.x || glm::cross(b-a,c-a).x>=0.f) continue;
                    const auto z=[&](glm::vec3 p) { return hand*(p.z-node.y); };
                    if (std::abs(std::min({z(a),z(b),z(c)})-half)<.01 &&
                        std::max({z(a),z(b),z(c)})>half+1.5 &&
                        std::min({a.y,b.y,c.y})<4.f && std::max({a.y,b.y,c.y})>20.f) closed=true;
                }
                CHECK(closed);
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
