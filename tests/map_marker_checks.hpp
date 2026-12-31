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
