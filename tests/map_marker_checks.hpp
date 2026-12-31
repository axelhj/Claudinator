#pragma once

#include "province_atlas.hpp"

#include <doctest.h>

TEST_CASE("map marker reuse across ocean wrap, chart changes, zoom levels and new worlds") {
    using namespace town;
    using namespace town::province;
    // Force collisions as well as direct hits. Coordinates in the
    // cache are chart local even after panning a full world away.
    const auto cache=std::make_shared<AtlasSheet::Cache>(31);
    const Point at(5723190.,-9715410.),size(482.,284.);
    const Point wrap(kChartSide*kChartSpan,0.);
    int towns=0,airports=0;
    for (int seed:{42,73,42}) for (unsigned id:{0u,kDesertRegion}) {
        const auto frame=planet(seed)[id];
        for (auto view: {atlas::Camera{at,325.},atlas::Camera{at+wrap,325.},
                         atlas::Camera{at,11200.},atlas::Camera{at-wrap,1700.}}) {
            const auto prior=AtlasSheet::make(frame,view,size);
            const auto next=AtlasSheet::make(frame,view,size,{},cache);
            REQUIRE(prior.cities.size()==next.cities.size());
            REQUIRE(prior.symbols.size()==next.symbols.size());
            for (std::size_t i=0;i<prior.cities.size();++i) {
                ++towns;
                CHECK(prior.cities[i].position==next.cities[i].position);
                CHECK(prior.cities[i].population==next.cities[i].population);
            }
            for (std::size_t i=0;i<prior.symbols.size();++i) {
                ++airports;
                CHECK(prior.symbols[i].position==next.symbols[i].position);
                CHECK(prior.symbols[i].rank==next.symbols[i].rank);
            }
        }
    }
    CHECK(towns>0);
    CHECK(airports>0);
}

TEST_CASE("map marker surveys cancel on a different scale or a disjoint pan") {
    using namespace town;
    using namespace town::province;
    const auto frame=planet(42)[0];
    const Point at(5723190.,-9715410.),size(1280.,720.);
    const atlas::Camera view{at,14700.};
    const auto sheet=AtlasSheet::viewport(view,size);
    CHECK(sheet.covers(view,size));
    CHECK(sheet.relevant({at+Point(7000000.,0.),13000.},size));
    CHECK_FALSE(sheet.relevant({at+Point(25000000.,0.),13000.},size));
    CHECK_FALSE(sheet.relevant({at,6200.},size));
    std::stop_source stop;
    stop.request_stop();
    const auto stopped=AtlasSheet::make(frame,view,size,{},{},stop.get_token());
    CHECK(stopped.cities.empty());
    CHECK(stopped.symbols.empty());
    CHECK_FALSE(stopped.covers(view,size));
}

TEST_CASE("map keeps each abandoned strip in its own chart and out of the ticket list") {
    using namespace town;
    MapPlaces places;
    std::array<abandoned::Field,2> sites{};
    sites[0].centre={124.5,-202.};
    sites[1].centre={9513.,72500.};
    places.abandonedFields.include(sites);
    places.abandonedFields.include(sites);
    REQUIRE(places.abandonedFields.dots.size()==2);
    CHECK(places.abandonedFields.dots[0]==sites[0].centre);
    CHECK(places.abandonedFields.dots[1]==sites[1].centre);
    CHECK_FALSE(places.cycleAirfield(false));
    CHECK_FALSE(places.cycleAirfield(true));
    CHECK_FALSE(places.cycleAirfield(false,true));
    const auto regions=planet(42);
    const auto offset=regions[2].origin-regions[0].origin;
    places.abandonedFields.include(sites,offset);
    REQUIRE(places.abandonedFields.dots.size()==4);
    const auto wrapped=atlas::nearest(places.abandonedFields.dots[2],glm::dvec2(0),false);
    CHECK(wrapped==sites[0].centre-glm::dvec2(kChartSpan,0.));
}
