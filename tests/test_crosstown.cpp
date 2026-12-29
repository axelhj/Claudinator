#include "crosstown.hpp"
#include "road_components.hpp"
#include "shared_plan.hpp"
#include <doctest.h>

TEST_CASE("crosstown: city links reach both districts and the interregional network on four ramps") {
    const auto& plan=plan42();
    const auto& net=plan.roads();
    town::RoadComponents components(net);
    int divided=0,local=0,diamonds=0;
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& road=net.roads[i];
        if (!road.crosstown) continue;
        CAPTURE(i);
        if (road.kind==town::RoadKind::Highway) ++divided;
        else ++local;
        REQUIRE(road.pts.size()>12);
        CHECK(plan.roadHasAccess(i));
        CHECK_FALSE(road.dirt);
        bool highway=false;
        for (std::size_t j=0;j<net.roads.size();++j) {
            const auto& trunk=net.roads[j];
            if (trunk.kind==town::RoadKind::Highway && !trunk.crosstown && trunk.continental &&
                components.root(i)==components.root(j)) highway=true;
        }
        CHECK(highway);
        int entry=0,exit=0;
        for (const auto& ramp:net.roads) if (ramp.slip) {
            const auto connects=[&](auto q){
                return std::find(road.pts.begin(),road.pts.end(),q)!=road.pts.end();
            };
            entry+=connects(ramp.pts.front());
            exit+=connects(ramp.pts.back());
        }
        CHECK(entry==exit);
        if (entry>=2) ++diamonds;
        for (auto end:{road.pts.front(),road.pts.back()}) {
            CAPTURE(end.x); CAPTURE(end.y);
            const auto tile=plan.roadLayout(town::layoutAt(end));
            REQUIRE(tile);
            double best=1.e10;
            for (const auto& r:tile->roads) for (auto p:r.pts) best=std::min(best,glm::distance(p,end));
            CHECK(best<.002);
        }
    }
    MESSAGE(divided," cross-city highways, ",local," local roads, ",diamonds," diamond junctions");
    CHECK(divided>=2);
    CHECK(local>0);
    CHECK(diamonds>=divided);
    CHECK(town::crosstown::diamondCentre(net).has_value());
}
