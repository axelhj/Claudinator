#pragma once

#include "mountain_handoffs.hpp"
#include "province_survey.hpp"
#include "province_grade.hpp"
#include "road_mesh_samples.hpp"

#include <doctest.h>
#include <cstdlib>
#include <map>

namespace viaduct_test {
using namespace pass_test;

struct Survey {
    const town::Plan& plan;
    int roads=0,spans=0,piers=0,tall=0;
    double longest=0.,highest=0.,clearance=1.e6,deepest=0.,fill=0.,grade=0.,total=0.,elevated=0.;
    const town::Viaduct* best=nullptr;
    double peak=0.;

    void route(const town::Road& r,const std::vector<const town::Viaduct*>& decks) {
        const Route path(r);
        ++roads;
        total+=path.arc.back();
        const auto& land=plan.island();
        const auto& levels=r.profile().grade;
        for (std::size_t k=1;k<levels.size();++k)
            grade=std::max(grade,double(std::abs(levels[k]-levels[k-1]))/town::kGradeStep);
        for (double s=59.;s<path.arc.back();s+=96.) {
            const auto v=path.at(s);
            const auto gap=path.height(s)-land.groundBeforeRoadCuts(v);
            deepest=std::max(deepest,-gap);
            if (std::none_of(decks.begin(),decks.end(),[&](const auto* d){return d->over(s);}))
                fill=std::max(fill,gap);
        }
        for (const auto* deck:decks) {
            if (!deck->crossing || deck->ramp>5. || deck->river) continue;
            ++spans;
            elevated+=deck->s1-deck->s0;
            longest=std::max(longest,deck->s1-deck->s0);
            REQUIRE(deck->piers.size()>=2);
            auto prev=deck->s0;
            for (double s:deck->piers) {
                ++piers;
                CHECK(s-prev<=town::kPierSpacing+.01);
                prev=s;
                const auto p=path.at(s);
                const auto h=path.height(s);
                const auto height=h-land.groundBeforeRoadCuts(p);
                highest=std::max(highest,height);
                tall+=height>30.;
                if (height>peak && deck->s0>=40. && deck->s1+40.<path.arc.back()) {
                    peak=height;
                    best=deck;
                }
                for (double offset:{-12.,0.,12.}) {
                    const auto q=path.at(s,offset);
                    clearance=std::min(clearance,h-land.groundBeforeRoadCuts(q));
                }
            }
        }
    }

    void inspect() {
        const auto& net=plan.roads();
        std::map<std::size_t,std::vector<const town::Viaduct*>> structures;
        for (const auto& deck:net.viaducts) structures[deck.road].push_back(&deck);
        for (std::size_t i=0;i<net.roads.size();++i) {
            const auto& r=net.roads[i];
            if (!r.continental || r.town>=0 || r.kind!=town::RoadKind::Highway || !r.grade || r.slip) continue;
            route(r,structures[i]);
        }
        const auto& f=plan.frame();
        MESSAGE("seed "<<f.worldSeed<<" region "<<f.id<<" province "<<f.province.x<<","<<f.province.y
                <<" highways "<<roads<<" km "<<total*.001<<" spans "<<spans<<" on "<<piers<<" piers"
                <<" km elevated "<<elevated*.001<<" longest "<<longest<<" highest "<<highest
                <<" over 30m "<<tall<<" min shoulder gap "<<clearance
                <<" max cut "<<deepest<<" fill "<<fill<<" grade "<<grade);
        REQUIRE(best);
    }
};

inline void bearings(const town::Plan& plan,const town::Viaduct& deck) {
    const Route path(plan.roads().roads[deck.road]);
    road_mesh_test::RoadMeshes roads{plan,true,{}};
    for (double station:{deck.s0,deck.s1}) {
        CAPTURE(deck.road); CAPTURE(station);
        phys::World world;
        cells(path.at(station),48.,[&](grid::CellCoord cell){world.addStatic(gen::cellColliders(plan,cell));});
        world.step();
        for (double direction:{-1.,1.}) {
            const auto lane=[&](double s) { return path.at(s,6.75*direction); };
            const auto start=station-26.*direction;
            const auto origin=lane(start);
            const auto axis=glm::normalize(lane(start+direction)-origin);
            phys::Vehicle car(world,gen::carSpec(gen::Model::Sedan),
                              {origin.x,path.height(start)+.18,origin.y},float(std::atan2(axis.x,axis.y)));
            double progress=-26.,error=0.;
            int loss=0,air=0;
            for (int k=0;k<730 && progress<20.;++k) {
                const auto p=car.precisePosition();
                const P position(p.x,p.z);
                progress=glm::dot(position-origin,axis)-26.;
                const auto s=station+direction*progress;
                const auto target=lane(s+7.*direction)-position;
                const auto forward=car.body(1.f)[2];
                const auto delta=std::remainder(std::atan2(target.x,target.y)-
                    std::atan2(double(forward.x),double(forward.z)),6.283185307179586);
                const auto turn=float(std::clamp(-1.6*delta,-1.,1.));
                car.drive({.throttle=car.forwardSpeed()<16.f ? .75f : 0.f,.steer=turn},phys::World::kStep);
                world.step();
                car.afterStep();
                if (std::abs(progress)<16.) {
                    error=std::max(error,glm::distance(lane(s),position));
                    air=car.wheelsOnGround()<2 ? air+1 : 0;
                    loss=std::max(loss,air);
                }
            }
            CAPTURE(direction);
            CHECK(progress>=20.);
            CHECK(error<1.2);
            CHECK(loss<3);
        }
        for (double lane:{-6.75,-3.25,3.25,6.75}) {
            CAPTURE(lane);
            double previous=0.;
            for (double ds=-15.;ds<=15.;ds+=.25) {
                CAPTURE(ds);
                const auto s=station+ds;
                const auto p=path.at(s,lane);
                const auto h=path.height(s);
                const auto floor=world.groundBelow(p.x,p.y,h+1.5,h-3.);
                CAPTURE(p.x); CAPTURE(p.y); CAPTURE(h); CAPTURE(floor);
                REQUIRE(std::abs(floor-h)<.21);
                if (ds>-15.) REQUIRE(std::abs(floor-previous)<.115);
                previous=floor;
                REQUIRE(roads.covered(p,Material::Asphalt));
                CAPTURE(roads.top);
                REQUIRE(std::abs(roads.top-h)<.4);
            }
        }
    }
}

}

TEST_CASE("streaming highways cross valleys on supported decks with four continuous traffic lanes"
          * doctest::test_suite("full")) {
    const auto* count=std::getenv("TOWN_VALLEY_SURVEY");
    const int n=count ? std::clamp(std::atoi(count),1,12) : 1;
    for (int i=0;i<n;++i) {
        const auto seed=i<4 ? 42u : i<8 ? 7u : 29032u;
        const auto chart=town::planet(seed)[unsigned(i)%2];
        auto f=town::province::startingWindow(chart);
        if (i%4>=2) f=town::province::window(chart,f.province+town::province::Key{2,-1});
        CAPTURE(seed); CAPTURE(i);
        const town::Plan plan(f);
        viaduct_test::Survey survey{plan};
        survey.inspect();
        if (survey.best) viaduct_test::bearings(plan,*survey.best);
    }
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
        const auto profile=province::profile(net,0,land,std::array{a,b});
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
