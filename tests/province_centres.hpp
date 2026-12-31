#pragma once

#include "province_blocks.hpp"
#include "road_components.hpp"

#include <doctest.h>
#include <set>

inline void checkProvinceCentres() {
    using namespace town;
    using namespace town::province;
    const Plan plan(planet(42).front(),Showcase::Industry);
    int polygons=0,faces=0,combined=0,occupied=0;
    for (unsigned id=1;id<=18;++id) {
        CAPTURE(id);
        const int n=2+int(id%3);
        const Settlement town{id,{120.,-230.},n==2 ? 11000 : n==3 ? 45000 : 410000,{}};
        Centre city(plan,town);
        Centre::Block grid,again;
        REQUIRE(city.grid(grid,town.centre,Quarter::Market,n,1,0));
        REQUIRE(city.grid(again,town.centre,Quarter::Market,n,1,0));
        REQUIRE(grid.streets.size()==again.streets.size());
        for (std::size_t k=0;k<grid.streets.size();++k) CHECK(grid.streets[k].pts==again.streets[k].pts);
        const auto exits=grid.exits;
        city.insert(std::move(grid));
        RoadComponents network(city.links);
        const auto root=network.rootAt(city.gate);
        REQUIRE(root);
        for (const auto p:exits) CHECK(network.rootAt(p)==root);
        std::set<std::pair<double,double>> points;
        int edges=0,diagonals=0;
        double shortest=1e6,longest=0.;
        for (std::size_t k=0;k<city.links.roads.size();++k) {
            CHECK(network.root(k)==*root);
            const auto& road=city.links.roads[k];
            REQUIRE(road.pts.size()>=2);
            for (auto p:road.pts) points.emplace(p.x,p.y);
            for (std::size_t i=1;i<road.pts.size();++i) {
                ++edges;
                const auto delta=glm::abs(road.pts[i]-road.pts[i-1]);
                if (std::min(delta.x,delta.y)>10.) {
                    CHECK(road.kind==RoadKind::Street);
                    ++diagonals;
                } else {
                    shortest=std::min(shortest,glm::length(delta));
                    longest=std::max(longest,glm::length(delta));
                }
            }
        }
        CHECK(longest>1.3*shortest);
        const int blocks=edges-int(points.size())+1;
        CHECK(blocks==(2*n-1)*2*n-int(city.mergedLots.size())+diagonals);
        polygons+=2*diagonals;
        faces+=blocks;
        combined+=int(city.mergedLots.size());
        const auto lots=buildPlots(plan.island(),city.hoods,city.links,false,city.mergedLots);
        CHECK(std::count_if(lots.begin(),lots.end(),[](auto& p){return p.square;})==1);
        CHECK(std::count_if(lots.begin(),lots.end(),[](auto& p){return p.civic;})==1);
        for (const auto& broad:city.mergedLots) {
            REQUIRE(broad.hood==1);
            const auto expected=n==4 || glm::distance(broad.centre,town.centre)<108.+kCentreFringe
                ? grid::Zone::Downtown : grid::Zone::Residential;
            CHECK(broad.zone==expected);
            for (const auto& lot:lots) if (lot.seed==broad.seed) {
                CHECK(lot.size.x>=50.);
                CHECK(lot.zone==expected);
                ++occupied;
            }
        }
    }
    MESSAGE(polygons," triangles in ",faces," market blocks, ",occupied," of ",combined," merged lots placed");
    CHECK(polygons>.18*faces);
    CHECK(polygons<.22*faces);
    CHECK(combined>=18);
    CHECK(occupied>combined/2);
}
