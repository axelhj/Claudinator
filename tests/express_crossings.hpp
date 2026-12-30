#pragma once

#include "station_clearance.hpp"
#include "gen/railway.hpp"
#include "gen/colliders.hpp"
#include "physics.hpp"
#include "shared_plan.hpp"
#include <doctest.h>
#include <limits>

TEST_CASE("express station: a short parallel road can pass beneath the hall without crossing the rails") {
    town::Railway rail;
    rail.pts={{1000,2500},{1012,2516},{1024,2532}};
    for (int side:{-1,1}) {
        const town::ExpressHall hall(rail,1,side);
        const auto at=[&](double x,double z) { return hall.world({x,z}); };
        glm::dvec2 a,b;
        REQUIRE(hall.span(at(0,-50),at(0,40),4.,a,b));
        CHECK(glm::distance(a,at(0,-20))<.001);
        CHECK(glm::distance(b,at(0,20))<.001);
        CHECK(hall.span(at(-.5,-2.),at(.5,2.),.1,a,b));
        CHECK(hall.span(at(9.8,-12),at(9.8,12),3.5,a,b));
        CHECK_FALSE(hall.span(at(10.2,-12),at(10.2,12),3.5,a,b));
        CHECK_FALSE(hall.span(at(-20,26),at(20,21),3.5,a,b));
        CHECK(hall.span(at(-100,33),at(100,-19),3.,a,b));
    }
}

namespace express_test {
inline void check(const town::Plan& plan) {
    const auto& rail=plan.railway();
    int halls=0,sweeps=0;
    for (const auto& stop:rail.stations) {
        const auto i=std::size_t(std::lround(stop.s/rail.step))%rail.pts.size();
        const town::ExpressHall hall(rail,i,stop.side);
        const auto near=plan.roadsNear(hall.centre-55.,hall.centre+55.);
        struct Lane {glm::dvec2 a,b; double half;};
        std::vector<Lane> lanes;
        for (const auto& ref:near.roads) hall.roads(*ref.road,[&](auto a,auto b) {
            if (glm::distance(a,b)>.1) lanes.push_back({a,b,.5*ref.road->width});
        });
        if (lanes.empty()) continue;
        CAPTURE(stop.town);
        ++halls;
        gen::CellColliders shell{};
        shell.cell=grid::cellAt(rail.pts[i].x,rail.pts[i].y);
        // Keep only railway geometry for the sweeps. Traffic, parked
        // cars and neighbouring buildings are independent of this test.
        for (int mode:{0,1,2,3}) {
            CAPTURE(mode);
            std::vector<Vertex> mesh;
            gen::addRailway(mesh,plan,shell.cell,mode%3,mode==3);
            float brick=std::numeric_limits<float>::max();
            for (const auto& v:mesh) {
                if (Material(v.material)==Material::Brick) brick=std::min(brick,v.pos.y);
                if (mode==3) shell.triangles.push_back(v.pos);
            }
            CHECK(brick==doctest::Approx(rail.height[i]+town::kPlatformUp).epsilon(.00001));
        }
        phys::World world;
        world.addStatic(shell);
        world.step();
        for (const auto& lane:lanes) {
            const auto d=glm::normalize(lane.b-lane.a);
            const auto side=glm::dvec2(-d.y,d.x);
            for (const auto sign:{-1.,0.,1.}) for (double y:{1.1,2.1,3.1,4.1}) {
                const auto point=[&](glm::dvec2 p) {
                    const auto q=p+side*(sign*std::max(0.,lane.half-.76));
                    return glm::dvec3(q.x,y+plan.island().ground(p),q.y);
                };
                const auto a=point(lane.a),b=point(lane.b);
                const auto dir=glm::vec3(glm::normalize(b-a));
                const auto length=float(glm::distance(a,b));
                CHECK(world.sphereCast(a,dir,length,.64f)>=length-.01f);
                CHECK(world.sphereCast(b,-dir,length,.64f)>=length-.01f);
                sweeps+=2;
            }
        }
    }
    MESSAGE("Station halls above roads ",halls,", lane clearance sweeps ",sweeps);
    CHECK(halls>0);
    CHECK(sweeps>=24);
}
}

TEST_CASE("express station: an underpass stays open at every detail level and in physics") {
    express_test::check(plan42());
}
TEST_CASE("express station: village traffic can pass below the main island halls" * doctest::test_suite("full")) {
    express_test::check(planOf(town::planet(42).front()));
}
