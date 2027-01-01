#pragma once

#include "map_quarries.hpp"

#include <doctest.h>
#include <cmath>

TEST_CASE("quarry: map starts at nearest works, follows the haul road and lands clear of traffic") {
    using Site=terrain::Quarry;
    using Point=glm::dvec2;
    town::MapQuarries map;
    CHECK_FALSE(map.cycle({1.,3.}));
    const Site a{16,{10503.,639.},{1.,0.},123.,22.,84.,6.,3};
    const Site b{17,{803.,-539.},{0.,-1.},141.,28.,118.,6.,4};
    const terrain::Quarries field({a,b});
    map.load(&field);
    const auto player=b.centre+Point(36.,198.);
    const auto* first=map.cycle(player);
    REQUIRE(first);
    CHECK(first->seed==b.seed);
    const auto p=map.entry(b);
    CHECK(glm::distance(p,b.gate())>b.shoulder+10.);
    CHECK(b.surface(p,103.).height==doctest::Approx(b.top));
    CHECK(map.under(p,1.)==first);
    CHECK_FALSE(map.under(p,300.));
    CHECK_FALSE(map.under(p+Point(3.,16.),1.));
    auto last=b.gate();
    map.haulRoads(player,200.,[&](Point start,Point end) {
        CHECK(start==last);
        CHECK(glm::distance(start,end)<100.);
        last=end;
    });
    CHECK(last==b.ramp(1.));
    const auto* second=map.cycle(player);
    REQUIRE(second);
    CHECK(second->seed==a.seed);
    CHECK(map.cycle(player)==first);
}

TEST_CASE("quarry: the map follows a full size hillside entry across terrain cells") {
    const terrain::Quarry q{42,{2543615.,-2027007.},{.6,.8},168.*std::sqrt(30.),47.,112.,4.,4,true};
    town::MapQuarries map;
    const terrain::Quarries field({q});
    map.load(&field);
    auto last=q.gate();
    map.haulRoads(last,100.,[&](glm::dvec2 start,glm::dvec2 end) {
        CHECK(start==last);
        CHECK(glm::distance(start,end)<100.);
        CHECK(q.local(end).x==doctest::Approx(-q.turn));
        CHECK(field.near(end));
        last=end;
    });
    CHECK(last==q.ramp(1.));
}
