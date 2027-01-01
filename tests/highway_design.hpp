#pragma once

#include "province_grade.hpp"
#include "province_corridor.hpp"
#include "gen/road_junction.hpp"
#include <doctest.h>

TEST_CASE("a motorway can bridge a shallow saddle without moving a nearby junction") {
    using namespace town::province;
    std::vector<Level> levels;
    for (int j=0;j<=60;++j) {
        const double gap=std::max(0.,15.-1.55*std::abs(j-30));
        const double h=150.-gap;
        levels.push_back({j*32.,h,h,false,h});
    }
    std::uint64_t seed=0;
    while (rng::hash(seed,960)%4) ++seed;
    auto pinned=levels;
    bridgeSaddles(pinned,0,30,seed);
    bridgeSaddles(pinned,30,60,seed);
    CHECK(pinned[30].h==135.);
    bridgeSaddles(levels,0,60,seed);
    CHECK(levels[30].h==150.);
    CHECK(levels[30].ground==135.);
    for (std::size_t k=1;k<levels.size();++k) CHECK(std::abs(levels[k].h-levels[k-1].h)<=32.*gradeLimit(true));
}

TEST_CASE("highway and arterial vertical curves respect the approach grade even at a sudden ravine") {
    using namespace town;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p) {
        return 200.+std::min(0.,std::abs(p.x-1024.)-224.)*.76;
    });
    for (auto kind:{RoadKind::Highway,RoadKind::Arterial}) {
        RoadNet net;
        auto& road=net.roads.emplace_back();
        road.kind=kind;
        road.width=kind==RoadKind::Highway ? kHighwayWidth : kArterialWidth;
        road.pts={{0.,0.},{512.,0.},{1024.,0.},{1536.,0.},{2048.,0.}};
        struct Pin { std::size_t vertex; };
        const Pin a{0},b{4};
        const auto profile=province::profile(net,0,land,std::array{a,b},net.viaducts);
        const auto& g=profile.grade;
        REQUIRE(g.size()==513);
        const auto limit=kind==RoadKind::Highway ? .066 : .084;
        double worst=0.,jump=0.;
        for (std::size_t i=1;i<g.size();++i) {
            worst=std::max(worst,std::abs(g[i]-g[i-1])/kGradeStep);
            if (i>=2) jump=std::max(jump,std::abs(g[i]-2.*g[i-1]+g[i-2])/kGradeStep);
        }
        CAPTURE(limit);
        CHECK(worst<limit+.00001);
        CHECK(jump<.022);
        REQUIRE(net.viaducts.size()==1);
        const auto& deck=net.viaducts[0];
        CHECK(deck.over(1024.));
        CHECK(deck.s1-deck.s0>190.);
        CHECK(profile.baseHeight(1024.)>105.);
        CHECK(profile.baseHeight(1024.)<185.);
    }
}

TEST_CASE("a long road chord keeps the bank between adjacent highway viaducts at every LOD") {
    using namespace gen::roadparts;
    town::RoadNet net;
    net.roads.resize(2);
    for (double offset:{170.,32.,84.}) {
        auto& deck=net.viaducts.emplace_back();
        deck.road=offset==84.;
        deck.s0=offset; deck.a0=offset+3.;
        deck.a1=offset+49.; deck.s1=offset+52.;
        deck.ramp=3.;
    }
    const terrain::Island land(42);
    for (int lod:{0,1,2}) {
        std::vector<Vertex> mesh;
        Ctx context{land,{},{},lod,MeshBuilder(mesh)};
        roadSpans(context,net,0);
        const double arc=16.;
        double from=0.;
        bool raised=false;
        for (double end:{32.,35.,81.,84.,170.,173.,219.,222.,254.}) {
            CAPTURE(lod); CAPTURE(end);
            const auto to=spanCut(context,arc,from,254.-arc);
            REQUIRE(to+arc==end);
            const auto mid=arc+.5*(from+to);
            CHECK(bool(deckBetween(context,mid,mid))==raised);
            if (end==32. || end==84. || end==170. || end==222.) raised=!raised;
            from=to;
        }
        roadSpans(context,net,1);
        CHECK(spanCut(context,arc,0.,238.)==68.);
    }
}

TEST_CASE("a regional route can turn between successive mountain spurs without a deep cut") {
    using namespace town::province;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,Point p) {
        const auto ridge=std::max(0.,1.-std::abs(std::abs(p.x)-4200.)/1600.);
        return 140.+440.*ridge*glm::clamp(1.-glm::sign(p.x)*p.y/1200.,0.,1.);
    });
    Sketch region{};
    const std::vector<town::Airfield> fields;
    const town::province::Survey survey(land,region,fields);
    for (bool highway:{true,false}) {
        std::vector<Point> path;
        for (int i=-100;i<=100;++i) path.emplace_back(i*240.,0.);
        const auto direct=path;
        followValleys(survey,path,highway);
        CHECK(path.front()==direct.front());
        CHECK(path.back()==direct.back());
        Exposure risk(survey.height(path[0]));
        double bend=0.;
        auto axis=Point(1.,0.);
        for (std::size_t k=1;k<path.size();++k) {
            const auto edge=path[k]-path[k-1];
            risk.step(glm::length(edge),survey.height(path[k]),highway ? .066 : .084);
            bend=std::max(bend,glm::distance(axis,glm::normalize(edge)));
            axis=glm::normalize(edge);
        }
        CAPTURE(highway);
        CHECK(risk.peak<30.);
        CHECK(bend<.06);
    }
}

TEST_CASE("a city flyover preserves the graded valley crossings farther along the same motorway") {
    using namespace town;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p) {
        const double axis=std::min(std::abs(p.x-2048.),std::abs(p.x-10240.));
        return 200.-std::clamp((360.-axis)*.65,0.,128.);
    });
    RoadNet net;
    auto& trunk=net.roads.emplace_back();
    trunk.kind=RoadKind::Highway;
    trunk.continental=true;
    trunk.town=-1;
    trunk.width=kHighwayWidth;
    for (int i=0;i<=96;++i) trunk.pts.emplace_back(128.*i,0.);
    Viaduct city;
    city.road=0;
    city.crossing=true;
    city.s0=5888.; city.a0=6016.;
    city.a1=6272.; city.s1=6400.;
    city.ramp=128.;
    city.h0=city.h1=200.;
    city.rise=10.;
    city.piers={6060.,6228.};
    city.under={6144.};
    net.viaducts.push_back(city);
    gradeRoads(net,land);
    province::surveyLevels(net);
    const auto& g=trunk.profile().grade;
    REQUIRE(g.size()==3073);
    CHECK(trunk.gradeAt(6144.)>=210.);
    double outer=0.,ramp=0.;
    for (std::size_t k=1;k<g.size();++k) {
        const double slope=std::abs(g[k]-g[k-1])/kGradeStep;
        if (std::abs(k*kGradeStep-6144.)>600.) outer=std::max(outer,slope);
        else ramp=std::max(ramp,slope);
    }
    CHECK(outer<.0661);
    CHECK(ramp<.1201);
    REQUIRE(net.viaducts.size()==3);
    for (double s:{2048.,6144.,10240.}) {
        const auto owns=[&](const auto& deck){return deck.over(s);};
        REQUIRE(std::count_if(net.viaducts.begin(),net.viaducts.end(),owns)==1);
        const auto& deck=*std::find_if(net.viaducts.begin(),net.viaducts.end(),owns);
        CHECK(deck.piers.size()>=2);
        CHECK(town::spanInCell(trunk,deck,grid::cellAt(s,0.)));
    }
}

TEST_CASE("both ends of a valley deck stop before the girder seat enters the valley wall") {
    using namespace town;
    for (unsigned width:{128u,144u,176u,212u,246u,272u}) {
        terrain::Island land(width);
        land.setGroundProfile([](std::uint64_t halfWidth,glm::dvec2 p) {
            return 200.+std::min(0.,std::abs(p.x-1024.)-double(halfWidth))*.76;
        });
        RoadNet net;
        auto& road=net.roads.emplace_back();
        road.kind=RoadKind::Highway;
        road.width=kHighwayWidth;
        road.pts={{0.,0.},{2048.,0.}};
        struct Pin { std::size_t vertex; };
        const auto grade=province::profile(net,0,land,std::array{Pin{0},Pin{1}},net.viaducts);
        CAPTURE(width);
        REQUIRE(net.viaducts.size()==1);
        const auto& deck=net.viaducts.front();
        CHECK(std::abs(deck.s0+deck.s1-2048.)<.01);
        for (double s:{deck.s0,deck.s1})
            CHECK(grade.baseHeight(s)-land.ground({s,0.})>3.1);
    }
}

TEST_CASE("a deep highway cutting blends back into the hillside across cell borders") {
    using namespace town;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p) {
        return 40.+std::clamp((512.-std::abs(p.x-4096.))*.3,0.,144.);
    });
    RoadNet net;
    auto& road=net.roads.emplace_back();
    road.kind=RoadKind::Highway;
    road.width=kHighwayWidth;
    road.continental=true;
    road.town=-1;
    for (int i=0;i<=64;++i) road.pts.emplace_back(128.*i,0.);
    gradeRoads(net,land);
    province::surveyLevels(net);
    const auto cuts=roadCuts(net,land);
    const auto ground=[&](double x,double z) {
        return cuts.apply({x,z},land.groundBeforeRoadCuts({x,z}));
    };
    // Keep the existing bench underneath the carriageways. On a
    // crest, overlapping eight-metre samples can lower it further.
    terrain::Cut bench;
    bench.half=road.halfCorridor()+16.;
    bench.batter=1.65;
    for (double x=4032.;x<=4160.;x+=8.) {
        bench.pts.emplace_back(x,0.);
        bench.floor.push_back(float(road.gradeAt(x)-.24));
    }
    bench.pts.emplace_back(4160.,0.);
    bench.floor.push_back(std::numeric_limits<float>::quiet_NaN());
    bench.buildIndex();
    for (double x:{4095.98,4096.,4096.02}) {
        const auto level=road.gradeAt(x);
        const auto hill=land.groundBeforeRoadCuts({x,0.});
        REQUIRE(hill-level>55.);
        for (double direction:{-1.,1.}) {
            const auto priorBench=bench.apply({x,direction*12.},hill);
            CHECK(std::abs(ground(x,direction*12.)-priorBench)<.001);
            CHECK(ground(x,direction*210.)==hill);
            auto prior=ground(x,0.);
            double worst=0.;
            for (double z=.25;z<=210.;z+=.25) {
                const auto h=ground(x,direction*z);
                worst=std::max(worst,std::abs(h-prior));
                prior=h;
            }
            CHECK(worst<.45);
        }
    }
    for (double edge:{-160.,-64.,0.,64.,160.})
        CHECK(std::abs(ground(4095.98,edge)-ground(4096.02,edge))<.05);
    CHECK(ground(128.,128.)==40.);
}
