#pragma once

#include "geography.hpp"
#include "gen/upland.hpp"
#include "terrain_outer.hpp"
#include "wild.hpp"

#include <doctest.h>

TEST_CASE("regional relief: broad chains, alpine belts and wooded cones share the road survey") {
    using namespace terrain::belts;
    int total=0,tundra=0,giant=0,shorter=0,country=0,distant=0;
    for (int j=-42;j<=42;++j) for (int i=-42;i<=42;++i) {
        const auto chain=Chain::draw(42,{i,j});
        if (!chain.length) continue;
        ++total;
        if (chain.length>pitch) {
            ++country;
            REQUIRE(chain.length<=405000.);
            REQUIRE(chain.length>=295000.);
            for (double fraction:{-.86,.86}) {
                const auto p=chain.centre+chain.axis*(fraction*chain.length);
                const auto cell=glm::ivec2(glm::floor(p/pitch));
                if (std::abs(cell.x-i)<2 && std::abs(cell.y-j)<2) continue;
                ++distant;
                const auto& survey=Vicinity::around(42,p);
                CHECK(std::any_of(survey.chains.begin(),survey.chains.begin()+survey.count,
                                  [&](const Chain& c){return c.salt==chain.salt;}));
            }
        }
        tundra+=chain.tundra;
        giant+=chain.summit>6000.;
        shorter+=chain.summit<2000.;
        REQUIRE(chain.summit<=8000.);
        REQUIRE(chain.summit>=1000.);
    }
    CHECK(country>total*.01);
    CHECK(country<total*.055);
    CHECK(distant>0);
    CHECK(giant>total*.12);
    CHECK(giant<total*.17);
    CHECK(tundra>total*.12);
    CHECK(tundra<total*.17);
    CHECK(shorter>total*.025);
    CHECK(shorter<total*.07);
    const auto surveyed=[](Point p,double detail) {
        return terrain::outer::sample(42,p,120000.,0.,detail,true).height;
    };
    for (double detail:{0.,1.}) {
        const auto summit=surveyed({-3891919.,4276612.},detail);
        CHECK(summit>7000.);
        CHECK(summit<=8000.);
        CHECK(surveyed({-3948056.,4057628.},detail)>2200.);
        const auto p=Point(-3925910.,3877160.);
        const double h=surveyed(p,detail);
        CHECK(h>700.);
        CHECK(h<1150.);
        CHECK(sample(42,p,120000.,0.,detail).pine>.95);
    }
    // A chain can span several survey cells. The neighbourhood cache
    // must not introduce a step at either side of an edge.
    for (int j=-70;j<=70;++j) {
        const Point p(5.*pitch,j*14155.);
        const Point at(.6*p.x-.8*p.y,.8*p.x+.6*p.y);
        const Point n(.006,.008);
        REQUIRE(std::abs(surveyed(at+n,1.)-surveyed(at-n,1.))<.2);
    }
}

TEST_CASE("regional relief: glacial valleys, exposed walls and scattered peaks survive both surveys") {
    using namespace terrain::belts;
    const Point summit(-3891919.,4276612.);
    for (double detail:{0.,1.}) {
        int count=0,valley=0,wall=0,peaks=0;
        const auto height=[&](Point p){return terrain::outer::sample(42,p,120000.,0.,detail,true).height;};
        for (int j=-30;j<=30;++j) for (int i=-30;i<=30;++i) {
            const auto p=summit+Point(i,j)*500.;
            const double h=height(p);
            const auto slope=std::hypot(h-height(p+Point(105.,0.)),h-height(p+Point(0.,105.)))/105.;
            ++count;
            valley+=h<1150.;
            wall+=slope>.8;
            peaks+=h>6350.;
        }
        CHECK(valley>count/50);
        CHECK(wall>count/10);
        CHECK(peaks>count/50);
        CHECK(peaks<count/4);
        // No spur or hanging valley may reach the coastal exclusion strip.
        CHECK(sample(42,summit,3200.,0.,detail).rise==0.);
    }
    const auto cell=glm::ivec2(glm::floor(rotate(summit)/pitch));
    const auto chain=Chain::draw(42,cell);
    // Cross multiple glacial divides. Randomisation of the adjoining
    // troughs must not introduce a vertical seam at the intervening ridge.
    double sharpest=0.;
    for (int i=-36000;i<=36000;i+=2) {
        const Point p(i,3520.);
        const auto next=p+Point(2.,0.);
        sharpest=std::max(sharpest,std::abs(alpineRise(chain,p,p,200.,6400.,1.)-
                                             alpineRise(chain,next,next,200.,6400.,1.)));
    }
    CHECK(sharpest<9.);
}

TEST_CASE("regional relief: woodland passes retain canopy between the isolated cones") {
    const auto land=town::province::terrainBase(town::planet(42)[0]);
    const glm::dvec2 p(-3925910.,3877160.);
    auto site=gen::upland::habitat(land,p,735.);
    REQUIRE(site.pine>.9);
    CHECK(site.canopy(.18,0.)>.55);
    site.pine=0.;
    CHECK(site.canopy(.18,0.)>.4);
    CHECK(site.canopy(.81,.3)==0.);
    CHECK(gen::upland::habitat(land,p,1160.).canopy(.18,.3)==0.);
}

TEST_CASE("continental geography: five regions vary terrain, tree mix and cultivated land") {
    using namespace terrain::geography;
    const auto land=town::province::terrainBase(town::planet(42)[0]);
    const town::RoadNet empty;
    std::array<int,5> dry{},fields{},peaks{};
    for (int j=-50;j<=50;++j) for (int i=-50;i<=50;++i) {
        const auto p=Point(i,j)*190000.;
        if (land.shore(p)<1000.) continue;
        const auto area=at(land.seed(),p);
        for (int k=0;k<5;++k) if (area.cities==profiles[k].cities) {
            ++dry[k];
            fields[k]+=town::landAt(land,empty,p).cultivation>.5;
            peaks[k]+=land.ground(p)>1400.;
        }
    }
    for (const int count:dry) REQUIRE(count>170);
    CHECK(fields[0]>.35*dry[0]);
    CHECK(fields[0]*dry[1]>fields[1]*dry[0]*3);
    CHECK(peaks[1]*dry[0]>peaks[0]*dry[1]*2);
    CHECK(conifers(.75f,300.f,profiles[1].pines)>conifers(.75f,300.f,profiles[2].pines)*2);
}

TEST_CASE("regional drainage: frequent small brooks feed narrow sources and indexed water tiles" *
          doctest::test_suite("full")) {
    // Stage 119 had 435 sources in these four provinces. The starter
    // city and its default streaming window can move as settlements do.
    auto frame=town::startRegion(42);
    frame.province={-15,15};
    frame.neighbours=6;
    const town::Plan plan(frame);
    const auto& water=plan.island().watershed();
    int springs=0,woodland=0,major=0;
    glm::dvec2 last(1.e20);
    const auto reaches=water.reaches();
    bool downhill=true;
    for (const auto& r:reaches) {
        const double length=glm::distance(r.from.position,r.to.position);
        if (last!=r.from.position) {
            ++springs;
            woodland+=length<30.;
            REQUIRE(r.from.halfWidth<2.2);
        }
        major+=length>100.;
        downhill&=r.from.surface>r.to.surface;
        last=r.to.position;
    }
    REQUIRE(woodland>40);
    CHECK(major>100);
    MESSAGE("Seed 42 sources ",springs,", previous 435, including ",woodland," woodland streams");
    CHECK(springs>435*40);
    CHECK(springs<435*60);
    CHECK(downhill);
    const auto p=reaches[reaches.size()/2].from.position;
    std::vector<std::size_t> nearby;
    water.visit(p-2048.,p+2048.,[&](std::size_t i,const auto&) { nearby.push_back(i); });
    CHECK(nearby.size()<reaches.size()/50);
    CHECK(std::is_sorted(nearby.begin(),nearby.end()));
    CHECK(std::adjacent_find(nearby.begin(),nearby.end())==nearby.end());
    for (std::size_t i=0;i<reaches.size();++i)
        if (glm::distance(reaches[i].from.position,p)<2048.)
            REQUIRE(std::binary_search(nearby.begin(),nearby.end(),i));
}
