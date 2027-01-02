#include "horse.hpp"
#include "shared_plan.hpp"
#include "start_region.hpp"
#include "gen/road_mesh.hpp"
#include "gen/square.hpp"
#include <doctest.h>
#include <algorithm>
#include <cmath>

TEST_CASE("horse meshes have continuous skin weights and the requested ear height") {
    for (bool giant:{false,true}) {
        const auto mesh=horse::model(giant);
        REQUIRE(!mesh.empty());
        CHECK(mesh.size()%3==0);
        float lo=100,hi=-100;
        int errors=0;
        for (const auto& v:mesh) {
            lo=std::min(lo,v.pos.y);
            hi=std::max(hi,v.pos.y);
            if (!(std::abs(glm::length(v.normal)-1)<.01f) ||
                !(std::abs(glm::dot(v.weights,glm::vec4(1))-1)<.001f)) ++errors;
            for (int j=0;j<4;++j) if (v.joints[j]>=horse::Count || v.weights[j]<0.f) ++errors;
        }
        CHECK(errors==0);
        CHECK(lo==doctest::Approx(0.));
        CHECK(hi==doctest::Approx(horse::height));
        MESSAGE("Horse model triangles ",mesh.size()/3);
    }
}

TEST_CASE("horses roam the starter square and dry countryside, planting each hoof during stance") {
    const auto& plan=planOf(town::startRegion(42));
    const horse::Pair pair(plan);
    CHECK(pair.trails[0].size()==7.);
    CHECK(pair.trails[1].size()==1000.);
    const auto& small=pair.trails.front();
    const auto square=std::find_if(plan.plots().begin(),plan.plots().end(),
        [&](const auto& p){return p.square && p.centre==small.centre;});
    REQUIRE(square!=plan.plots().end());
    const auto furniture=gen::squareLayout(*square);
    for (const auto& trail:pair.trails) {
        const auto a=trail.pose(plan,0.);
        MESSAGE("Horse ",trail.size()," m starts at ",a.origin.x,", ",a.origin.y,", ",a.origin.z,
                " offset from centre ",a.origin.x-plan.startCentre().x,", ",a.origin.z-plan.startCentre().y);
        CHECK(trail.visible(a.origin));
        CHECK_FALSE(trail.visible(a.origin+glm::dvec3(100000.,0,0)));
        CHECK(glm::distance(a.origin,trail.pose(plan,trail.period()).origin)<.01);
        CHECK(glm::distance(a.origin,trail.pose(plan,.5*trail.period()).origin)>trail.size());
        for (int k=0;k<256;++k) {
            const auto time=k*trail.period()/256.;
            const auto pose=trail.pose(plan,time);
            const auto next=trail.pose(plan,time+.001);
            const auto p=glm::dvec2(pose.origin.x,pose.origin.z);
            if (trail.giant) {
                CHECK_FALSE(plan.metro().tile(town::layoutAt(p)));
                CHECK_FALSE(plan.waterReserved(p));
                CHECK(plan.island().shore(p)>0.);
                CHECK(glm::distance(p,plan.startCentre())<15000.);
            } else {
                const auto d=p-square->centre;
                const auto q=glm::dvec2(glm::dot(d,square->right()),glm::dot(d,square->front));
                CHECK(glm::all(glm::lessThan(glm::abs(q)+3.,square->size*.5)));
                for (const auto& bed:furniture.beds) CHECK(glm::distance(bed,q)>2.6);
                for (const auto& stand:furniture.pitches) CHECK(glm::distance(stand,q)>3.);
                CHECK(glm::distance(q,glm::dvec2(0,furniture.basin))>4.5);
            }
            int planted=0;
            for (int i=0;i<4;++i) {
                const auto c=horse::fetlock(i);
                const auto sole=[&](const horse::Pose& frame) {
                    const auto joint=frame.joints[horse::Leg+i*3+2];
                    return frame.origin+glm::dvec3(joint*glm::vec4(c.x,0,c.z,1));
                };
                if (glm::distance(sole(pose),sole(next))<trail.size()*.000001) ++planted;
            }
            CHECK(planted>=2);
        }
    }
}
