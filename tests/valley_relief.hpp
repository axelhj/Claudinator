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
                const auto natural=terrain::outer::sample(land.seed(),p,coast,0.,1.).height;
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
