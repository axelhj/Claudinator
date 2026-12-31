#pragma once

#include "province_grade.hpp"
#include "province_corridor.hpp"
#include "gen/road_junction.hpp"
#include <doctest.h>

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
