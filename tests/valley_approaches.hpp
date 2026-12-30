#pragma once
#include "terrain.hpp"
#include "regions.hpp"
#include "roads.hpp"
#include <doctest.h>

TEST_CASE("continental overlap keeps a downstream valley without enlarging the wet bank") {
    const terrain::RiverReach river{1,{{-71.,-148.},.2,15.},{{-71.,166.},.12,15.}};
    const terrain::Watershed water({river});
    CHECK(water.valleyGrade({-71.,0.},3.,250.)<5.);
    CHECK(water.valleyGrade({-71.,0.},20.,19.)==19.);
    CHECK(water.valleyGrade({5000.,0.},3.,250.)==250.);
    CHECK(water.reachesNear({1600.,0.}).empty());
    CHECK_FALSE(water.sample({1600.,0.}));
    // Cross multiple lookup cells. Neither the cell edges nor the end
    // of the valley may form a new step on the way back to high ground.
    double last=water.valleyGrade({-71.,0.},3.,250.);
    for (double x=-67.;x<5000.;x+=4.) {
        const double h=water.valleyGrade({x,0.},3.,250.);
        CHECK(std::abs(h-last)<.44);
        last=h;
    }
    auto brook=river;
    brook.kind=terrain::Watercourse::Stream;
    CHECK(terrain::Watershed({brook}).valleyGrade({-71.,0.},3.,250.)==250.);
}

TEST_CASE("continental overlap preserves the jungle river crossing and its original streets") {
    const auto frame=town::planet(42)[town::kJungleRegion];
    terrain::Island land(frame.terrainSeed,frame.coreBounds(),terrain::kMainlandRadius,false);
    land.setPlanet();
    land.setJungle();
    land.setWatershed(terrain::buildWatershed(land));
    land.setWatershed(terrain::addInlandWater(land));
    const glm::dvec2 street(39641.986,53116.453),exit(39216.50,53108.29);
    const auto before=land.ground(street),bank=land.ground(exit);
    land.extendMainland();
    CHECK(land.shore(street)>15000.);
    CHECK(std::abs(land.ground(street)-before)<2.);
    CHECK(std::abs(land.ground(exit)-bank)<2.);
    for (int i=0;i<32;++i) {
        const auto p=street+glm::dvec2(i-16.,0.);
        CHECK(std::abs(land.ground(p)-land.ground(p+glm::dvec2(0.,2.)))<.42);
    }
}

TEST_CASE("a low river ramp does not jump back up to a distant hill under a strong junction pull") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p){return p.x<1500.?218.:12.;});
    town::RoadNet net;
    auto& road=net.roads.emplace_back();
    road.kind=town::RoadKind::Arterial;
    road.width=8.;
    road.pts={{0.,0.},{2200.,0.},{2495.,0.},{2500.,0.}};
    auto& deck=net.viaducts.emplace_back();
    deck.road=0;
    deck.river=true;
    deck.s0=2200.; deck.s1=2495.; deck.a0=2270.; deck.a1=2425.;
    deck.h0=deck.h1=12.;
    deck.ramp=70.;
    deck.rise=5.;
    town::gradeRoads(net,land);
    REQUIRE(road.profile().baseHeight(2425.)>90.);
    for (double s=2170.;s<2500.;s+=.5) {
        const double top=road.gradeAt(s);
        CHECK(std::abs(road.gradeAt(s+.5)-top)<.106);
        if (deck.clearUnder(s)) CHECK(top>=deck.top(s,0.)-.02);
    }
    CHECK(road.gradeAt(2500.)==doctest::Approx(town::roadHeight(land,road.pts.back())));
}
