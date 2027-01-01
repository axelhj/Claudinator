#pragma once

#include "road_components.hpp"
#include "shared_plan.hpp"
#include <doctest.h>

// Walk only published road endpoints. A crossing without a junction, a
// ticket machine, a path through the woods and a second cul-de-sac are
// all insufficient to prove that the household has a way out.
TEST_CASE("country roads: streamed villages have a drivable exit or an occupied landing site" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    town::RoadComponents permanent(plan.roads());
    using Point=glm::dvec2;
    const auto prove=[&](Point start) {
        std::vector<std::pair<Point,int>> queue{{start,0}};
        town::JunctionSet visited{town::JunctionKey(start)};
        bool rescue=false;
        for (std::size_t n=0;n<queue.size();++n) {
            const auto [p,depth]=queue[n];
            if (const auto gate=permanent.rootAt(p);gate && plan.roadHasAccess(*gate)) return 1;
            if (const auto pad=plan.countryPad(town::layoutAt(p));pad && pad->entry==p) rescue=true;
            if (depth>=14) continue;
            const auto local=plan.countryRoads(p-.1,p+.1);
            for (const auto& ref:local.roads) {
                const auto& r=*ref.road;
                if (r.deadEnd || (r.pts.front()!=p && r.pts.back()!=p)) continue;
                const auto q=r.pts.front()==p?r.pts.back():r.pts.front();
                if (visited.insert(town::JunctionKey(q)).second) queue.emplace_back(q,depth+1);
            }
        }
        return rescue?2:0;
    };
    const auto& land=plan.island();
    int roads=0,pads=0;
    for (double offset:{215000.,-550000.}) {
        const auto centre=town::layoutAt(land.mainCentre()-offset*land.beachDir());
        for (int z=-6;z<=6;++z) for (int x=-6;x<=6;++x) {
            const auto tile=plan.countryVillage(centre+glm::ivec2(x,z));
            if (!tile) continue;
            REQUIRE_FALSE(tile->hoods.empty());
            const auto at=tile->hoods.front().centre;
            const int exit=prove(at);
            CAPTURE(at.x);
            CAPTURE(at.y);
            CHECK(exit!=0);
            if (exit==2) {
                CHECK(tile->plots.size()<15);
                const auto own=plan.countryPad(town::layoutAt(at));
                REQUIRE(own);
                CHECK(own->entry==at);
            }
            roads+=exit==1;
            pads+=exit==2;
        }
    }
    MESSAGE(roads," villages joined to the primary road network, ",pads," with remote air access");
    CHECK(roads>6);
    CHECK(roads>pads);
}
