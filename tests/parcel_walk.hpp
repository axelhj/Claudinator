#pragma once

#include "crowd/clearance.hpp"
#include "crowd/service_walks.hpp"
#include "crowd/walker.hpp"
#include "gen/parcel_sites.hpp"

#include <doctest.h>

TEST_CASE("passages: centimetre footsteps retain walking speed and sweep the full route far from the origin") {
    double baseline=0.;
    const glm::dvec2 origins[]={{0.,0.},{-295000.,311430.},{-3118224.,1690210.},{5327296.,-4741276.}};
    for (const auto shift:origins) {
        CAPTURE(shift.x);
        traffic::Lanes walk;
        auto& way=walk.lanes.emplace_back();
        way.pts={shift+glm::dvec2(.17,.33),shift+glm::dvec2(60.17,80.33)};
        way.halfWidth=crowd::service::kHalfWidth;
        traffic::measure(way);
        crowd::Walker w(walk,0,1.42,42);
        const auto start=w.precisePosition();
        int probes=0;
        double swept=0.,minSpeed=99.,maxSpeed=0.;
        crowd::Threats t;
        t.obstructed=[&](glm::dvec2 from,glm::dvec2 to) {
            ++probes;
            swept+=glm::distance(from,to);
            return false;
        };
        for (int i=0;i<1200;++i) {
            w.update(t,1.f/120.f);
            const auto v=double(glm::length(w.velocity()));
            minSpeed=std::min(minSpeed,v);
            maxSpeed=std::max(maxSpeed,v);
        }
        const auto d=glm::distance(start,w.precisePosition());
        CHECK(probes==1200);
        CHECK(minSpeed>1.1);
        CHECK(maxSpeed-minSpeed<.0005);
        CHECK(std::abs(swept-d)<.00001);
        CHECK(std::abs(minSpeed*10.-d)<.001);
        if (!baseline) baseline=d;
        CHECK(std::abs(d-baseline)<.00001);
    }
}

TEST_CASE("passages: real hulls, a basement cut and the street wall let a pedestrian walk through in Jolt") {
    using namespace gen;
    using namespace crowd;
    phys::World world;
    for (int tilt:{0,7,8,9,10,11,12,13,15,16,31}) {
        CAPTURE(tilt);
        CellColliders site;
        site.cell={-11742,8842};
        const auto origin=grid::cellOrigin(site.cell);
        town::Plot lot;
        lot.hood=1;
        lot.size={22.8+.28*tilt,33.};
        lot.front={.6,.8};
        lot.centre=origin+glm::dvec2(132.,124.);
        lot.rowFloors=5;
        lot.seed=42+tilt;
        lot.outline={town::Profile::Court,std::uint8_t(tilt)};
        const town::Neighbourhood hood;
        const town::PlotRef ref{&lot,&hood,-2};
        site.buildings={parcel::wing(ref,origin,true),parcel::wing(ref,origin,false)};
        for (auto& p:site.buildings) {
            p.base=12.f;
            p.footing=11.4f;
            site.boxes.push_back(buildingBoxes(p).front());
        }
        const auto& front=site.buildings[0];
        const auto& back=site.buildings[1];
        std::vector<Vertex> ground;
        MeshBuilder m(ground);
        m.quad({128,12,128},{0,0,128},{128,0,0});
        REQUIRE(armoury::fits(front)==(tilt>=16));
        if (armoury::fits(front)) {
            auto stair=armoury::locate(front);
            stair.steps=18;
            armoury::cut(ground,front);
            armoury::collide(site.boxes,stair);
        }
        for (const auto& v:ground) site.triangles.push_back(v.pos);
        const auto bodies=world.addStatic(site);
        for (int side:{-1,1}) {
            traffic::Lanes graph;
            graph.lanes.resize(2);
            auto& lane=graph.lanes[0];
            lane.pts=service::path(lot,side,front,back);
            REQUIRE(lane.pts.size()>=4);
            lane.next={1};
            lane.halfWidth=crowd::service::walkWidth(front);
            traffic::measure(lane);
            auto& link=graph.lanes[1];
            link.pts={lane.pts.back(),lane.pts.back()+lot.front*3.1};
            link.link=true;
            traffic::measure(link);
            Walker w(graph,0,.03,42);
            Threats t;
            float feet=12.f;
            bool grounded=true;
            int blocked=0;
            for (int step=0;step<2900 && !w.lane();++step) {
                Clearance space(world,.25f,1.7f,feet,grounded);
                t.obstructed=[&](glm::dvec2 from,glm::dvec2 to) {
                    const bool hit=space.obstructed(from,to);
                    blocked+=hit;
                    return hit;
                };
                w.update(t,1.f/45.f);
                space.settle(w.precisePosition(),feet,grounded);
            }
            CHECK(w.lane()==1);
            CHECK(grounded);
            CHECK(feet==doctest::Approx(12.f));
            CHECK(blocked==0);
        }
        world.remove(bodies);
    }
}

TEST_CASE("passages: a missed terrain seam is distinct from a step off the edge") {
    using namespace gen;
    phys::World world;
    CellColliders site;
    site.cell={-319,282};
    const auto origin=grid::cellOrigin(site.cell);
    std::vector<Vertex> ground;
    MeshBuilder m(ground);
    m.quad({135,27,84},{0,0,2},{.9996f,0,0});
    m.quad({137,27,84},{0,0,2},{.9996f,0,0});
    for (const auto& v:ground) site.triangles.push_back(v.pos);
    const auto bodies=world.addStatic(site);
    crowd::Clearance space(world,.25f,1.7f,27.f,true);
    const auto seam=origin+glm::dvec2(136,84.5);
    REQUIRE(world.groundBelow(seam.x,seam.y,27.38f,26.35f)==26.35f);
    CHECK_FALSE(space.obstructed(seam-glm::dvec2(.02,0),seam));
    float y=0.f;
    bool grounded=false;
    space.settle(seam,y,grounded);
    CHECK(grounded);
    CHECK(y==doctest::Approx(27.f));
    const auto drop=origin+glm::dvec2(138.001,84.5);
    CHECK(space.obstructed(drop-glm::dvec2(.02,0),drop));
    const auto pit=origin+glm::dvec2(139,84.5);
    CHECK(space.obstructed(pit-glm::dvec2(.02,0),pit));
    world.remove(bodies);
}
