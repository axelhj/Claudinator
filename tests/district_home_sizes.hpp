#pragma once

#include "gen/building_area.hpp"
#include "gen/cell.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <array>
#include <cmath>

namespace home_sizes {

// Triangulate relative to a local corner. Some seed 42 plots lie several
// million metres from the origin, where absolute cross products lose cm².
template<class T>
double area(const town::ParcelRing<T>& ring) {
    double twice=0.;
    const glm::dvec2 origin(ring[0]);
    for (int i=1;i+1<ring.count;++i) {
        const auto a=glm::dvec2(ring[i])-origin,b=glm::dvec2(ring[i+1])-origin;
        twice+=a.x*b.y-a.y*b.x;
    }
    return .5*std::abs(twice);
}

}

TEST_CASE("residential footprints: 35 and 60 square metres use the occupied ground polygon") {
    using B=gen::BuildingType;
    gen::Placement home;
    home.lot={{-20,-20},{20,20}};
    for (auto type:{B::Villa,B::Victorian,B::RowHouse}) {
        home.type=type;
        CHECK(gen::minimumFootprint(home)==35.);
        home.footprint={{-3,-4},{2,3}};
        CHECK(gen::meetsMinimumFootprint(home));
        home.footprint.max.y-=.01f;
        CHECK_FALSE(gen::meetsMinimumFootprint(home));
    }
    home.type=B::Shed;
    home.footprint={{0,0},{2,3}};
    CHECK(gen::meetsMinimumFootprint(home));
    home.type=B::Villa;
    home.cottage=true;
    CHECK(gen::meetsMinimumFootprint(home));
    home.cottage=false;
    for (auto type:{B::Loft,B::HighRise}) {
        home.type=type;
        CHECK(gen::minimumFootprint(home)==60.);
        home.footprint={{-4,-3},{6,3}};
        CHECK(gen::meetsMinimumFootprint(home));
        home.footprint.max.y-=.01f;
        CHECK_FALSE(gen::meetsMinimumFootprint(home));
    }
    home.type=B::Loft;
    home.apartments=8;
    home.outline.shape=town::Profile::Triangle;
    home.footprint={{-5,-5},{5,5}};
    CHECK(gen::footprintArea(home)==doctest::Approx(50.));
    CHECK_FALSE(gen::meetsMinimumFootprint(home));
    home.footprint.max.x=7;
    CHECK(gen::footprintArea(home)==doctest::Approx(60.));
    CHECK(gen::meetsMinimumFootprint(home));
}

TEST_CASE("residential footprints: generated city homes and apartments fit their plots at full size") {
    using B=gen::BuildingType;
    const auto& plan=planOf(town::province::startingArea(town::planet(42).front()));
    const auto root=town::layoutAt(plan.startCentre());
    std::array<int,int(B::Count)> types{};
    int compact=0,angular=0,apartments=0,smallLots=0,tooSmall=0,smallModels=0,overhang=0;
    double smallestHouse=1.e9,smallestBlock=1.e9;
    // The core includes a shallow ordinary loft, the southern district
    // has compact shop houses, and the western suburb has rotated villas.
    for (glm::ivec2 step:std::array{glm::ivec2(0),glm::ivec2(0,1),glm::ivec2(-2,-1),glm::ivec2(-1,-1)}) {
        const auto key=root+step;
        const auto tile=plan.layout(key);
        REQUIRE(tile);
        constexpr int n=town::kCellsPerLayoutSide;
        for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
            const grid::CellCoord cell{key.x*n+x,key.y*n+z};
            for (const auto& b:gen::planCell(plan,cell)) {
                if (b.cottage || b.type==B::Shed) continue;
                const bool block=b.type==B::Loft || b.type==B::HighRise || b.apartments || b.rowFloors;
                const double minimum=block ? 60. : 35.;
                const auto ring=b.outline.ring(b.footprint.min,b.footprint.max);
                const double area=home_sizes::area(ring);
                if (area<minimum-.0001) ++tooSmall;
                if (block || b.type==B::Villa || b.type==B::Victorian || b.type==B::RowHouse) {
                    const auto model=b.model();
                    // A porch or garage cannot make an undersized house pass.
                    const auto walls=b.type==B::Villa ? model.villa.box :
                        b.type==B::Victorian ? model.victorian.box : gen::footprintOf(model);
                    if (home_sizes::area(b.outline.ring(walls.min,walls.max))<minimum-.0001) ++smallModels;
                }
                ++types[std::size_t(b.type)];
                angular+=b.outline.angular();
                apartments+=b.apartments>0;
                if (block) smallestBlock=std::min(smallestBlock,area);
                else if (b.type==B::Villa || b.type==B::Victorian || b.type==B::RowHouse)
                    smallestHouse=std::min(smallestHouse,area);
                if (b.plot==-1) continue;
                const auto& plot=b.plot>=0 ? plan.plots().at(std::size_t(b.plot)) :
                    tile->plots.at(std::size_t(-b.plot-2));
                compact+=plot.compact;
                const auto boundary=plot.boundary();
                if (home_sizes::area(boundary)<minimum-.0001) ++smallLots;
                const glm::dvec2 front(b.forward),right(front.y,-front.x);
                const auto origin=grid::cellOrigin(cell)+glm::dvec2(b.centre);
                for (auto p:ring) {
                    const auto vertex=origin+right*double(p.x)+front*double(p.y);
                    if (!boundary.contains(vertex,-.005)) { ++overhang; break; }
                }
            }
        }
    }
    MESSAGE("minimum house footprint ",smallestHouse,", apartment ",smallestBlock,", compact ",compact);
    for (auto type:{B::Villa,B::Victorian,B::RowHouse,B::Loft,B::HighRise})
        CHECK(types[std::size_t(type)]>10);
    CHECK(angular>100);
    CHECK(apartments>100);
    CHECK(compact>3000);
    CHECK(smallLots==0);
    CHECK(tooSmall==0);
    CHECK(smallModels==0);
    CHECK(overhang==0);
}
