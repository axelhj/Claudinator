#pragma once

#include "mountain_handoffs.hpp"
#include "road_surface.hpp"
#include "weather.hpp"
#include "province_survey.hpp"
#include <cstdlib>

namespace uphill {
using namespace pass_test;

struct Sample {
    std::size_t road;
    double start,sign,grade,altitude,bend,crest;
};
inline auto approaches(const town::Plan& plan,bool bridges) {
    std::vector<Sample> climbs;
    const auto& roads=plan.roads().roads;
    for (std::size_t i=0;i<roads.size();++i) {
        if (!town::mountainRoad(roads[i])) continue;
        const Route path(roads[i]);
        const auto inspect=[&](double s) {
            if (s<100. || s+100.>=path.arc.back()) return;
            const double grade=(path.height(s+70.)-path.height(s-70.))/140.;
            if (std::abs(grade)<(bridges ? .08 : .045)) return;
            const double direction=std::copysign(1.,grade);
            double bend=0.,crest=0.;
            for (double d=-85.;d<90.;d+=5.) {
                const auto a=path.at(s+d-8.),b=path.at(s+d),c=path.at(s+d+8.);
                crest=std::max(crest,(2.*path.height(s+d)-path.height(s+d-12.)-path.height(s+d+12.))/12.);
                bend=std::max(bend,glm::length(glm::normalize(c-b)-glm::normalize(b-a))/8.);
            }
            // Exclude hairpins. Even a level bend of radius 62.5 m
            // already calls for about 1 g at 90 km/h.
            if (bend>.016) return;
            climbs.push_back({i,s-80.*direction,direction,std::abs(grade),path.height(s),bend,crest});
        };
        if (bridges) {
            for (const auto& deck:plan.roads().viaducts) if (deck.road==i) {
                inspect(deck.s0);
                inspect(.5*(deck.s0+deck.s1));
                inspect(deck.s1);
            }
        } else for (double s=140.;s+140.<path.arc.back();s+=100.) inspect(s);
    }
    std::sort(climbs.begin(),climbs.end(),[](auto a,auto b){return a.grade*a.altitude>b.grade*b.altitude;});
    return climbs;
}

struct Result {
    double progress=0.,drift=0.,slip=0.;
    int loose=0,air=0;
    float min=1.e3f,max=0.f;
};

inline Result drive(const town::Plan& plan,phys::World& world,const Sample& c,gen::Model model,bool descend=false) {
    const Route path(plan.roads().roads[c.road]);
    const auto lane=[&](double d) {return path.at(c.start+c.sign*d,1.58*c.sign);};
    const auto a=lane(0.),f=glm::normalize(lane(3.)-a);
    const auto h=path.height(c.start);
    const float ground=world.groundBelow(a.x,a.y,h+1.5,h-3.);
    REQUIRE(std::abs(ground-h)<.28);
    phys::Vehicle car(world,gen::carSpec(model),{a.x,ground+.22,a.y},float(std::atan2(f.x,f.y)));
    constexpr float step=phys::World::kStep;
    // Settle the suspension on the actual grade before launch.
    for (int i=0;i<55;++i) {
        car.drive({.brake=true},step);
        world.step();
        car.afterStep();
    }
    const auto start=glm::vec3(car.body(1.f)[2]);
    world.bodies().SetLinearVelocity(car.id(),phys::toJolt(25.f*start));
    Result stats;
    int air=0;
    std::shared_ptr<town::DrivePaving> cache;
    for (int j=0;j<600;++j) {
        const auto pos=car.precisePosition();
        const auto p=P(pos.x,pos.z);
        const auto s=town::arcLength(path.road,p);
        stats.progress=(s-c.start)*c.sign;
        if (stats.progress>=155.) break;
        const auto forward=car.body(1.f)[2];
        const auto vel=car.velocity();
        const auto aim=lane(stats.progress+18.)-p;
        const auto delta=std::remainder(std::atan2(aim.x,aim.y)-
            std::atan2(double(forward.x),double(forward.z)),6.283185307179586);
        const auto speed=car.forwardSpeed();
        const auto steer=float(std::clamp(-delta*2.*speed*speed/(18.*9.),-1.,1.));
        const auto paved=town::pavedForDriving(plan,pos,&cache);
        const auto slip=std::abs(std::remainder(std::atan2(double(vel.x),double(vel.z))-
                            std::atan2(double(forward.x),double(forward.z)),6.283185307179586));
        const double error=glm::distance(lane(stats.progress),p);
        stats.loose+=!paved;
        stats.drift=std::max(stats.drift,error);
        stats.slip=std::max(stats.slip,slip);
        air=car.wheelsOnGround()<2 ? air+1 : 0;
        stats.air=std::max(stats.air,air);
        stats.min=std::min(speed,stats.min);
        stats.max=std::max(speed,stats.max);
        if (error>3.5 || slip>.7 || car.bikeDown()) break;
        const float input=std::abs(steer)>.18f ? std::copysign(1.f,steer) : 0.f;
        const bool brake=descend && (j<12 || speed>25.5f);
        car.drive({.throttle=brake ? -1.f : speed<25.f ? 1.f : 0.f,.steer=input,.keys=true,.asphalt=paved},step);
        world.step();
        car.afterStep();
    }
    return stats;
}
inline void survey(const town::Plan& plan,int limit,bool extensive=false,bool bridges=false) {
    auto climbs=approaches(plan,bridges);
    REQUIRE(!climbs.empty());
    if (bridges) MESSAGE(climbs.size()," steep bridge stations");
    // Exercise both the highest steep grades and abrupt changes of slope.
    if (!extensive && int(climbs.size())>limit)
        std::partial_sort(climbs.begin()+limit/2,climbs.begin()+limit,climbs.end(),
                          [](auto a,auto b){return a.crest>b.crest;});
    for (int j=0;j<std::min(limit,int(climbs.size()));++j) {
        const auto& c=climbs[j];
        const Route path(plan.roads().roads[c.road]);
        const auto mid=path.at(c.start+c.sign*80.);
        phys::World world;
        world.ice={plan.seed(),weather::icyRoads(gen::TreeSeason::Summer,weather::Mode::Auto)};
        cells(mid,106.,[&](grid::CellCoord cell){world.addStatic(gen::cellColliders(plan,cell));});
        for (auto model:{gen::Model::Sedan,gen::Model::SuperBike}) {
            const auto stats=drive(plan,world,c,model);
            CAPTURE(j);
            CAPTURE(model);
            CAPTURE(c.road);
            CAPTURE(c.start);
            CAPTURE(c.grade);
            CAPTURE(stats.drift);
            if (extensive)
                MESSAGE("Climb ",j," at ",mid.x,",",mid.y," altitude ",c.altitude," grade ",c.grade,
                        " curve ",c.bend," bike ",gen::isBike(model)," progress ",stats.progress,
                        " error ",stats.drift," slip ",stats.slip," air ",stats.air," loose ",stats.loose,
                        " speed ",stats.min,"..",stats.max);
            CHECK(stats.loose==0);
            CHECK(stats.progress>=155.);
            CHECK(stats.slip<.18);
            CHECK(stats.air<5);
        }
    }
}
}

TEST_CASE("mountain grip: sedan and superbike climb through summer crests at 90 km/h") {
    uphill::survey(plan42(),12);
}

TEST_CASE("mountain braking on generated descents stays on the paved lane" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    auto slopes=uphill::approaches(plan,false);
    REQUIRE(!slopes.empty());
    slopes.resize(std::min(slopes.size(),std::size_t(6)));
    for (auto slope:slopes) {
        slope.start+=160.*slope.sign;
        slope.sign=-slope.sign;
        const uphill::Route path(plan.roads().roads[slope.road]);
        const auto mid=path.at(slope.start+slope.sign*80.);
        phys::World world;
        uphill::cells(mid,106.,[&](grid::CellCoord cell){world.addStatic(gen::cellColliders(plan,cell));});
        const auto stats=uphill::drive(plan,world,slope,gen::Model::SuperBike,true);
        CAPTURE(slope.road); CAPTURE(slope.grade); CAPTURE(stats.drift);
        CHECK(stats.loose==0);
        CHECK(stats.progress>=155.);
        CHECK(stats.slip<.10);
        CHECK(stats.drift<2.);
    }
}

TEST_CASE("mountain grip: high alpine routes at 90 km/h" * doctest::test_suite("benchmark")) {
    const auto* count=std::getenv("TOWN_UPHILL");
    const int limit=count ? std::atoi(count) : 24;
    uphill::survey(town::Plan(town::province::window(town::planet(42)[0],{-15,15})),limit,true);
}

TEST_CASE("mountain grip: steep bridge entries, decks and exits in summer at 90 km/h" * doctest::test_suite("full")) {
    const auto* count=std::getenv("TOWN_BRIDGE_CLIMBS");
    const int limit=count ? std::max(1,std::atoi(count)) : 8;
    uphill::survey(plan42(),limit,count!=nullptr,true);
    if (!count) return;
    for (unsigned i=0;i<4;++i) {
        const auto chart=town::planet(42)[i%2];
        auto f=town::province::startingWindow(chart);
        if (i>=2) f=town::province::window(chart,f.province+town::province::Key{2,-1});
        CAPTURE(i);
        uphill::survey(town::Plan(f),limit,true,true);
    }
}
