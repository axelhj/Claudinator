#pragma once

#include "terrain_outer.hpp"
#include "province_survey.hpp"
#include "plan.hpp"
#include <doctest.h>

TEST_CASE("regional planning: continental highways cross the mountain belt" * doctest::test_suite("full")) {
    using Point=glm::dvec2;
    const auto frame=town::province::startingWindow(town::planet(42)[0]);
    const town::Plan plan(frame);
    const auto& land=plan.island();
    const auto survey=town::province::terrainBase(frame);
    int samples=0,alpine=0,sunken=0;
    double sum=0.,full=0.,worst=0.,highest=0.,walls=0.;
    double mismatch=0.;
    for (const auto& road:plan.roads().roads) {
        if (!road.continental || road.town>=0 || road.kind!=town::RoadKind::Highway || road.slip) continue;
        auto last=0.;
        for (std::size_t i=1;i<road.pts.size();++i) {
            const auto v=road.pts[i]-road.pts[i-1];
            const auto length=glm::length(v);
            for (;last<length;last+=250.) {
                const auto along=v/length,side=Point(-along.y,along.x);
                const auto p=road.pts[i-1]+last*along;
                const auto coast=land.shore(p);
                if (coast<4400.) continue;
                const auto natural=terrain::outer::sample(land.seed(),p,coast,0.,1.,true).height;
                const auto level=survey.height(p);
                ++samples;
                highest=std::max(highest,level);
                if (natural<1200.) continue;
                ++alpine;
                mismatch=std::max(mismatch,std::abs(land.height(p)-level));
                sum+=level;
                full+=natural;
                sunken+=natural-level>900.;
                worst=std::max(worst,natural-level);
                double height=0.;
                for (double offset:{-2200.,-2950.,2200.,2950.}) for (double distance:{-1500.,0.,1500.})
                    height+=land.height(p+along*distance+side*offset);
                const auto score=height/12.-level;
                walls=std::max(walls,score);
            }
            last-=length;
        }
    }
    REQUIRE(alpine>300);
    MESSAGE("highways: ",samples," samples, ",alpine," alpine, ",sunken," deep, mean ",sum/alpine," vs ",full/alpine," m, highest ",highest," m, worst ",worst," m");
    CHECK(sum/full>.65);
    CHECK(highest>1450.);
    CHECK(sunken*4<alpine);
    CHECK(walls<1200.);
    CHECK(mismatch<.1);
}

TEST_CASE("regional planning: a reserved crossing has continuous sloping shoulders") {
    terrain::ReliefMask relief;
    relief.protect({-40.,-5120.},{40.,5120.});
    relief.shapeShoulders(42);
    for (double z:{-4130.,-2048.,-10.,1.,1700.,4300.}) {
        for (double sign:{-1.,1.}) {
            CHECK(relief.weight({sign*40.,z})==0.);
            CHECK(relief.weight({sign*6400.,z})==1.);
            int gradual=0;
            double prior=0.;
            for (double x=0.;x<6200.;x+=12.) {
                const auto w=relief.weight({sign*x,z});
                CHECK(w>=0.);
                CHECK(w<=1.);
                CHECK(std::abs(w-prior)<.015);
                gradual+=w>.05 && w<.95;
                prior=w;
            }
            CHECK(gradual>96);
        }
    }
}

TEST_CASE("highway shoulders interpolate the exact nearest protected corner distance") {
    terrain::ReliefMask relief;
    std::vector<glm::ivec2> sites;
    Rng pattern(15);
    constexpr double pitch=1024.;
    for (int i=0;i<60;++i) {
        const glm::ivec2 cell(pattern.range(-43,44),pattern.range(-39,38));
        const auto p=(glm::dvec2(cell)+.5)*pitch;
        relief.protect(p,p);
        sites.push_back(cell);
    }
    relief.shapeShoulders(42);
    const auto copy=relief;
    const auto exact=[&](glm::ivec2 corner) {
        int closest=16;
        for (const auto cell:sites) {
            const auto v=corner-cell;
            const auto d=glm::max(glm::max(-v,v-1),glm::ivec2(0));
            closest=std::min(closest,d.x*d.x+d.y*d.y);
        }
        return double(std::sqrt(float(closest)));
    };
    for (int z=-45;z<=45;++z) for (int x=-50;x<=50;++x) {
        const glm::ivec2 c(x,z);
        const auto p=glm::dvec2(c)+glm::dvec2(.31,.77);
        const auto t=glm::fract(p);
        const double a=glm::mix(exact(c),exact(c+glm::ivec2(1,0)),t.x);
        const double b=glm::mix(exact(c+glm::ivec2(0,1)),exact(c+glm::ivec2(1,1)),t.x);
        const double d=glm::mix(a,b,t.y);
        const double width=3.+noise::gradient(rng::hash(42,0xF017),p/4.);
        const auto expected=d>=4. ? 1. : glm::smoothstep(0.,width,d);
        CAPTURE(x); CAPTURE(z);
        REQUIRE(copy.weight(p*pitch)==expected);
    }
}
