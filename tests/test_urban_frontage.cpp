#include "urban_frontage.hpp"
#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "parking_sites.hpp"
#include "shared_plan.hpp"
#include <doctest.h>
#include <set>

TEST_CASE("urban frontage respects hamlets, open suburbs and the limits of small centres") {
    town::Neighbourhood neighbourhood;
    neighbourhood.reach=360.;
    CHECK_FALSE(town::inUrbanCore(neighbourhood,{0.,0.}));
    neighbourhood.centreReach=128.;
    CHECK(town::inUrbanCore(neighbourhood,{20.,30.}));
    CHECK_FALSE(town::inUrbanCore(neighbourhood,{180.,0.}));
    CHECK(town::streetStoreys(neighbourhood,4,0,true)==4);
    neighbourhood.zone=grid::Zone::Downtown;
    neighbourhood.village=true;
    CHECK_FALSE(town::inUrbanCore(neighbourhood,{0.,0.}));
    neighbourhood.village=false;
    neighbourhood.suburb=true;
    CHECK_FALSE(town::inUrbanCore(neighbourhood,{0.,0.}));
    neighbourhood.suburb=false;
    std::set<int> heights;
    for (unsigned street=0;street<20;++street) for (unsigned house=0;house<30;++house) {
        const int n=town::streetStoreys(neighbourhood,street,house,!house);
        heights.insert(n);
        CHECK(std::abs(n-town::streetStoreys(neighbourhood,street,1,false))<=1);
    }
    const std::set<int> expected{4,5,6,7,8,9};
    CHECK(heights==expected);
}

TEST_CASE("urban frontage adds aligned addresses without changing public spaces or rural settlement" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42).front());
    std::set<std::uint64_t> ids;
    int checked=0;
    for (const auto& plot:plan.plots()) {
        if (!plot.rowFloors) continue;
        REQUIRE(plot.hood>=0);
        const auto& h=plan.hoods().at(std::size_t(plot.hood));
        CHECK_FALSE(h.village);
        CHECK_FALSE(h.suburb);
        CHECK(town::inUrbanCore(h,plot.centre));
        CHECK(plot.site==town::PublicSite::None);
        CHECK_FALSE(plot.square);
        CHECK_FALSE(plot.civic);
        CHECK(plot.parking==town::ParkingUse::None);
        CHECK(plot.size.x>=9.49);
        CHECK(plot.size.y>=10.59);
        CHECK(ids.insert(plot.seed).second);
        if (++checked<100) CHECK(town::plotClearOfRoads(plot,plan.roads()));
    }
    CHECK(checked>80);
    int built=0,stone=0,shops=0;
    const auto start=plan.startCentre();
    const auto centre=grid::cellAt(start.x,start.y);
    for(int dx=-1;dx<=1;++dx) for(int dz=-1;dz<=1;++dz) {
        const grid::CellCoord cell{centre.x+dx,centre.z+dz};
        const auto buildings=gen::planCell(plan,cell);
        for(const auto& b:buildings) {
            if(!b.rowFloors) continue;
            const auto model=b.model();
            REQUIRE(model.type==gen::BuildingType::Loft);
            CHECK(model.office.facade.floors==b.rowFloors);
            CHECK(b.rowFloors>=4);
            CHECK(b.rowFloors<=9);
            CHECK(b.walk.width>0);
            CHECK(b.footprint.size().x<=b.lot.size().x+.001f);
            CHECK(b.footprint.size().y<=b.lot.size().y+.001f);
            ++built;
            shops+=model.office.shops;
            stone+=b.stone!=gen::StoneHouse::None;
        }
    }
    MESSAGE("Additional buildings ",built,", shops ",shops,", stone ",stone);
    CHECK(built>=10);
    CHECK(shops>0);
    CHECK(stone>0);
}
