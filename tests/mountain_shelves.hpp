#pragma once

#include "gen/junction_layout.hpp"
#include "gen/road_parts.hpp"
#include "gen/terrain_mesh.hpp"
#include "ridge_landings.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

TEST_CASE("mountain roads: both shoulders meet the terrain between viaducts at least every 500 m") {
    const auto& plan=plan42();
    const auto& net=plan.roads();
    const auto& land=plan.island();
    gen::TerrainProbe terrain(land);
    double lowest=1.e7,tallest=0.,gap=0.,span=0.,gradeChange=0.;
    std::size_t bearings=0,transitions=0,cuts=0;
    for (std::size_t id=0;id<net.roads.size();++id) {
        const auto& r=net.roads[id];
        if (!town::mountainRoad(r)) continue;
        CAPTURE(id);
        if (town::engineeredPass(r)) {
            const auto& grade=r.profile().grade;
            for (std::size_t i=1;i+1<grade.size();++i)
                gradeChange=std::max(gradeChange,std::abs(grade[i+1]-2.*grade[i]+grade[i-1])/town::kGradeStep);
        }
        std::vector<glm::dvec2> spans;
        for (const auto& deck:net.viaducts) {
            if (deck.road!=id) continue;
            spans.emplace_back(deck.s0,deck.s1);
            span=std::max(span,deck.s1-deck.s0);
        }
        double arc=0.,last=0.;
        bool supported=true;
        for (std::size_t j=1;j<r.pts.size();++j) {
            const auto start=r.pts[j-1],axis=glm::normalize(r.pts[j]-start);
            const auto len=glm::distance(start,r.pts[j]);
            const glm::dvec2 shoulder(-axis.y*r.width*.5,axis.x*r.width*.5);
            for (double t=0.;t<len-1.e-6;t+=gen::kRoadPiece) {
                const double end=std::min(len,t+gen::kRoadPiece);
                const double s=arc+.5*(t+end);
                const auto centre=start+axis*(s-arc);
                const double surface=.5*(r.gradeAt(arc+t)+r.gradeAt(arc+end))+
                    gen::roadparts::liftOf(r.kind)+town::kLayerLift*r.layer;
                bool grounded=std::none_of(spans.begin(),spans.end(),[&](auto v){return s>=v.x && s<=v.y;});
                if (grounded && town::engineeredPass(r)) {
                    const auto high=land.groundBeforeRoadCuts(centre+shoulder);
                    const auto low=land.groundBeforeRoadCuts(centre-shoulder);
                    if (surface-std::min(high,low)>10.) {
                        // A substantial shelf must be attached to a slope
                        // within a road width, not an isolated earth mound.
                        const auto flank=shoulder*(8./glm::length(shoulder));
                        const double anchor=std::max({high,low,land.groundBeforeRoadCuts(centre),
                            land.groundBeforeRoadCuts(centre-flank),land.groundBeforeRoadCuts(centre+flank)});
                        CHECK(surface-anchor<10.);
                        ++cuts;
                    }
                }
                for (auto p:{centre-shoulder,centre,centre+shoulder}) {
                    const double exact=land.ground(p),drawn=terrain.height(p);
                    lowest=std::min(lowest,surface-std::max(exact,drawn));
                    const double rise=surface-std::min(exact,drawn);
                    if (grounded) tallest=std::max(tallest,rise);
                    if (rise>10.) grounded=false;
                    ++bearings;
                }
                if (grounded) {
                    gap=std::max(gap,s-last);
                    last=s;
                }
                transitions+=grounded!=supported;
                supported=grounded;
            }
            arc+=len;
        }
        gap=std::max(gap,arc-last);
    }
    MESSAGE(bearings," shoulder and centre heights, ",transitions," transitions, max span ",span,
            ", longest unsupported run ",gap,", highest bank ",tallest,", minimum clearance ",lowest);
    MESSAGE("Maximum change in grade over 4 m ",gradeChange);
    CHECK(gradeChange<.033);
    CHECK(cuts>=5);
    CHECK(transitions>=20);
    CHECK(lowest>0.);
    CHECK(tallest<=10.);
    CHECK(span>100.);
    CHECK(span<=500.);
    CHECK(gap<=500.);
}

TEST_CASE("mountain roads: a shelf is cut into a cliff, returns to natural ground and clears pier bearings") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p){return 101.+p.y*4.;});
    town::RoadNet net;
    town::Road road{town::RoadKind::Collector,7.2,0.,-1,false,{},1,-1};
    for (int k=0;k<=60;++k) road.pts.emplace_back(k*4.,0.);
    town::surveyedPass(road,{101.,101.},{std::vector<float>(61,101.f),{}});
    net.roads.push_back(std::move(road));
    town::Viaduct span;
    span.road=0;
    span.s0=80.;
    span.s1=160.;
    net.viaducts.push_back(span);
    const auto cuts=town::roadCuts(net,land);
    const auto bed=[&](glm::dvec2 p){return cuts.apply(p,land.ground(p));};
    for (double x:{40.,80.,160.,200.}) {
        for (double side:{-3.6,0.,3.6}) {
            CHECK(bed({x,side})<101.);
            CHECK(bed({x,side})>99.);
        }
        CHECK(bed({x,-38.})==land.ground({x,-38.}));
    }
    CHECK(bed({120.,-3.6})==land.ground({120.,-3.6}));
    CHECK(bed({82.,-3.6})<101.-town::kDeckDepth-1.);
    CHECK(bed({158.,-3.6})<101.-town::kDeckDepth-1.);
}

TEST_CASE("mountain roads: a long aerial crossing turns into the flank instead of splitting at a fake landing") {
    namespace ridge=town::mountain::ridge;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p){return 58.+2.*p.y;});
    std::vector<glm::dvec2> original;
    for (int i=0;i<=224;++i) original.emplace_back(4.*i,0.);
    const auto frozen=[](const auto& points) {
        ridge::Grade grade;
        for (std::size_t i=1;i<points.size();++i)
            grade.arc.push_back(grade.arc.back()+glm::distance(points[i-1],points[i]));
        const auto n=std::size_t(std::ceil(grade.arc.back()/town::kGradeStep))+1;
        grade.profile.grade.assign(n,120.f);
        grade.minimum.assign(n,120.);
        return grade;
    };
    const auto before=frozen(original);
    const auto gaps=ridge::longSpans(ridge::supports(land,original,before,0));
    REQUIRE(gaps.size()==1);
    const auto shifted=ridge::embed(land,original,before,gaps);
    REQUIRE(shifted.size()>100);
    CHECK(shifted.front()==original.front());
    CHECK(shifted.back()==original.back());
    const auto after=frozen(shifted);
    const auto spans=ridge::supports(land,shifted,after,0);
    REQUIRE(spans.size()==2);
    CHECK(ridge::longSpans(spans).empty());
    CHECK(spans[1].s0-spans[0].s1>20.);
    CHECK(land.ground(shifted[shifted.size()/2])>120.);
    for (const auto& deck:spans) CHECK(deck.s1-deck.s0<500.);
    auto split=spans;
    split[1].s0=split[0].s1+3.;
    CHECK(ridge::longSpans(split).size()==1);
    land.setGroundProfile([](std::uint64_t,glm::dvec2){return 55.;});
    CHECK(ridge::embed(land,original,before,gaps).empty());
}

TEST_CASE("mountain roads: a graded mouth and an unsurveyed through road share crossfall across a cell seam") {
    using namespace gen::roadparts;
    using P=glm::dvec2;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,P p){return 114.+.04*p.x+.02*p.y;});
    const P node(255.5,130.),x(1.,0.),u=glm::normalize(P(.6,.8));
    town::RoadNet net;
    net.roads.push_back({RoadKind::Collector,6.8,0.,-1,false,{node,node+u*50.,node+u*160.},1,-1});
    town::gradeMountainRoads(net,land,{{town::roadHeight(land,node),town::roadHeight(land,node+u*160.)}});
    net.roads.push_back({RoadKind::Arterial,8.,0.,-1,false,{node-x*150.,node,node+x*150.},0,-1});
    const auto& spur=net.roads[0];
    const auto& road=net.roads[1];
    const Near near{{&road,&spur},&net,{}};
    std::vector<Vertex> buffer;
    double reference=0.;
    const P wheel=node+P(1.9,1.3);
    for (int lod:{0,1,2}) for (int i:{0,1}) {
        const auto origin=grid::cellOrigin({i,0});
        Ctx c{land,{i,0},origin,lod,MeshBuilder(buffer)};
        const auto joins=junctionGrades(c,near,road);
        REQUIRE(joins.size()==1);
        const auto y=stripHeight(c,nullptr,nullptr,&joins,151.9,wheel,liftOf(road.kind));
        c.lod=0;
        const auto ramp=junctionGrades(c,near,spur);
        REQUIRE(ramp.size()==1);
        const auto z=stripHeight(c,&spur,nullptr,&ramp,glm::dot(wheel-node,u),wheel,liftOf(spur.kind));
        CHECK(y==doctest::Approx(z));
        if (reference) CHECK(y==doctest::Approx(reference));
        reference=y;
        CHECK(y>land.ground(wheel));
        JunctionLayout layout;
        layout.ranges={{&spur,0,0,0,0},{&road,0,0,0,0}};
        layout.discover(near,origin,{});
        const auto& mouths=layout.ranges[0].mouths.empty() ? layout.ranges[1].mouths : layout.ranges[0].mouths;
        REQUIRE(mouths.size()==1);
        CHECK(mouths.front().surveyed);
    }
}
