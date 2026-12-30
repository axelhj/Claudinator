#pragma once

#include "farm_water.hpp"
#include "gen/cell.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <unordered_set>

TEST_CASE("farm water: the whole barn and both shoulders must clear the bank") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2){return 12.;});
    land.setWatershed(terrain::Watershed({{1,{{-27.,-90.},10.,1.5},{{-27.,90.},10.,1.5},terrain::Watercourse::Stream}}));
    town::Farm farm;
    CHECK_FALSE(land.reservesWater(farm.site,14.));
    CHECK(land.reservesWater(farm.site-farm.u*28.));
    CHECK_FALSE(town::farmWater::yard(land,farm));
    farm.site.x=20.;
    CHECK(town::farmWater::yard(land,farm));
    CHECK_FALSE(town::farmWater::lane(land,{-62.,8.},{34.,8.},2.));
    CHECK_FALSE(town::farmWater::lane(land,{-22.,-62.},{-22.,84.},2.));
    CHECK(town::farmWater::lane(land,{-15.,-62.},{-15.,84.},2.));
    // The main lake is a depth map. A dry centre alone misses its edge.
    town::Lake lake;
    lake.hi={128.,128.};
    lake.depths.resize(town::Lake::kSide*town::Lake::kSide,3.f);
    land.setLake(std::move(lake));
    CHECK_FALSE(town::farmWater::clear(land,{-2.,30.},4.));
    CHECK(town::farmWater::clear(land,{-10.,30.},4.));
}

TEST_CASE("farm water: neither a permanent track nor a streamed farm puts the jungle barn in the river") {
    const auto& plan=planOf(town::planet(42)[town::kJungleRegion]);
    const auto& land=plan.island();
    const auto farm=town::farm(land,40,81);
    REQUIRE(land.reservesWater(farm.site));
    CHECK_FALSE(town::hasFarmstead(land,plan.hoods(),plan.roads(),farm));
    CHECK_FALSE(plan.farmstead(farm));
    const grid::CellCoord cell{94,191};
    for (const auto& building:gen::planCell(plan,cell)) {
        const auto p=grid::cellOrigin(cell)+glm::dvec2(building.centre);
        CHECK_FALSE(land.reservesWater(p));
    }

    std::unordered_set<std::uint64_t> permanent;
    int bad=0;
    for (const auto& track:plan.tracks()) {
        permanent.insert(grid::pack(track.farmI,track.farmJ));
        if (track.pts.empty() || land.reservesWater(track.pts.front(),34.)) ++bad;
    }
    CHECK_FALSE(permanent.contains(grid::pack(40,81)));
    CHECK(permanent.size()>1000);
    CHECK(bad==0);
    int wet=0,connected=0;
    // Independently streamed holdings do not have a prebuilt track.
    // The dry ones must retain their exact gate and reach a dry road.
    for (int z=-96;z<=96;++z) for (int x=-96;x<=96;++x) {
        const glm::ivec2 tile(x,z);
        if (plan.metro().tile(tile) || town::settlementDistrict(plan,tile)!=town::District::Farmstead) continue;
        const auto f=plan.farmAt(town::layoutCentre(tile));
        if (permanent.contains(grid::pack(f.i,f.j))) continue;
        if (land.reservesWater(f.site,30.)) {
            ++wet;
            CHECK_FALSE(plan.farmstead(f));
            continue;
        }
        if (!plan.farmstead(f)) continue;
        const auto streets=plan.roadLayout(tile);
        REQUIRE(streets);
        bool hasGate=false;
        for (const auto& r:streets->roads) {
            if (r.kind!=town::RoadKind::Collector || r.hood>=0 || r.sidewalk>0. || r.pts.size()<2) continue;
            hasGate|=r.pts.front()==f.site+f.v*18.;
            for (std::size_t k=1;k<r.pts.size();++k) {
                const auto a=r.pts[k-1],b=r.pts[k];
                const int steps=std::max(1,int(std::ceil(glm::distance(a,b)/3.)));
                for (int j=0;j<=steps;++j)
                    CHECK_FALSE(land.reservesWater(glm::mix(a,b,double(j)/steps),r.width*.5+1.));
            }
        }
        CHECK(hasGate);
        ++connected;
    }
    MESSAGE(permanent.size()," permanent holdings, ",wet," reserved sites, ",connected," dry district connections");
    CHECK(wet>0);
    CHECK(connected>0);
}
