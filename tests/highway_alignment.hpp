#pragma once

#include "highway_survey.hpp"
#include "roads.hpp"

#include <doctest.h>

namespace {
std::vector<glm::dvec2> testTrunk() {
    std::vector<glm::dvec2> line;
    for (int i=-37;i<=37;++i) line.emplace_back(i*422.,38.);
    return line;
}

double testRidges(std::uint64_t,glm::dvec2 p) {
    return 17.+.001*p.x+1930.*(1.-glm::smoothstep(260.,5100.,glm::length(p)));
}

TEST_CASE("highway survey: skirt a two kilometre summit without losing either junction or entering a reserve") {
    auto line=testTrunk();
    const auto a=line.front(),b=line.back();
    terrain::Island land(42);
    land.setGroundProfile(testRidges);
    const auto park=[](glm::dvec2 mid,double reach){return mid.y-reach>-900.;};
    town::survey::bypassRidges(line,[&](auto p){return land.ground(p);},park);
    REQUIRE(line.size()>2);
    CHECK(line.front()==a);
    CHECK(line.back()==b);
    double high=0.,worst=0.;
    for (std::size_t k=1;k<line.size();++k) {
        const auto v=line[k]-line[k-1];
        REQUIRE(v.x>0.);
        CHECK(park(line[k-1]+v*.5,glm::length(v)*.5+24.));
        high=std::max(high,line[k].y);
    }
    CHECK(high>4600.);
    town::RoadNet net;
    auto& r=net.roads.emplace_back();
    r.pts=line;
    r.width=town::kHighwayWidth;
    r.kind=town::RoadKind::Highway;
    town::gradeRoads(net,land);
    const double length=town::arcLength(r,b);
    REQUIRE(length<39000.);
    CHECK(r.gradeAt(0.)==doctest::Approx(town::roadHeight(land,a)));
    CHECK(r.gradeAt(length)==doctest::Approx(town::roadHeight(land,b)));
    for (double s=1.;s<=length;s+=1.)
        worst=std::max(worst,std::abs(r.gradeAt(s)-r.gradeAt(s-1.)));
    CHECK(worst<.15);
}

TEST_CASE("highway survey: the two banks of a narrow saddle require opposite deviations") {
    using P=glm::dvec2;
    const auto summit=[](P p){
        return 36.+924.*(1.-glm::smoothstep(80.,1280.,glm::length(p-P(-1550.,-610.))))+
                      868.*(1.-glm::smoothstep(80.,1280.,glm::length(p-P(1550.,610.))));
    };
    const auto protectedBanks=[](P p,double r){return std::abs(p.y)+r<1550.;};
    auto line=testTrunk();
    town::survey::bypassRidges(line,summit,protectedBanks);
    double left=0.,right=0.,high=0.;
    for (std::size_t k=1;k<line.size();++k) {
        const auto mid=.5*(line[k-1]+line[k]);
        const auto length=glm::distance(line[k-1],line[k]);
        CHECK(protectedBanks(mid,length*.5+24.));
        left=std::max(left,mid.y);
        right=std::min(right,mid.y);
        high=std::max({high,summit(mid),summit(line[k])});
    }
    CHECK(left>600.);
    CHECK(right< -600.);
    CHECK(high<125.);
    auto wider=testTrunk();
    town::survey::bypassRidges(wider,summit,[](P p,double r){return std::abs(p.y)+r<2100.;});
    for (std::size_t k=1;k<wider.size();++k) {
        CHECK(summit(wider[k])<125.);
        CHECK(summit(.5*(wider[k]+wider[k-1]))<125.);
    }
}

TEST_CASE("highway survey: keep low country and a mandatory constrained crossing unchanged") {
    auto line=testTrunk();
    const auto original=line;
    int probes=0;
    town::survey::bypassRidges(line,[](auto p){return 46.+.03*p.x;},[&](auto,double){++probes;return true;});
    CHECK(line==original);
    CHECK(probes==0);
    town::survey::bypassRidges(line,[](auto p){return testRidges(0,p);},[&](auto,double){++probes;return false;});
    CHECK(probes>0);
    CHECK(line==original);
}
}
