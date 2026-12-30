#pragma once

#include "gen/colliders.hpp"
#include "gen/railway.hpp"
#include "player.hpp"
#include "gen/terrain_mesh.hpp"
#include "trains.hpp"

#include <doctest.h>
#include <algorithm>
#include <array>

namespace rail_trip_checks {

// Follow the same boardable stopping unit through every turnout between
// the two most widely separated stops in the actual direction of travel.
// Advance the simulation clock faster on the open track only.
inline void journey(Trains& trains,const town::LocalRail& rail,int id,double longest) {
    const auto& line=rail.lines[id];
    const auto& r=line.route;
    const auto n=r.stations.size();
    std::size_t origin=0;
    for (std::size_t i=0;i<n;++i)
        if (std::abs(r.wrap(r.stations[(i+n-1)%n].s-r.stations[i].s)-longest)<.01) origin=i;
    trains.update(0.);
    const auto& units=trains.trains();
    const auto first=std::find_if(units.begin(),units.end(),[&](const auto& t){return t.line==id;});
    REQUIRE(first!=units.end());
    const int index=int(first-units.begin());
    const auto& train=units[index];
    const auto centre=[&](){return r.wrap(train.head-train.length()*.5);};
    double time=0.;
    const auto advance=[&](double dt){ time+=dt; trains.update(time); };
    for (int attempt=0;attempt<120 && train.stopped!=int(origin);++attempt)
        advance(std::max(1.,r.wrap(r.stations[origin].s-centre())/33.33));
    const auto board=[&](std::size_t stop) {
        const auto& st=rail.stations[line.firstStation+stop];
        REQUIRE(train.stopped==int(stop));
        const auto door=trains.doorNear(glm::vec3(st.platform.arrival),4.f);
        REQUIRE(door);
        CHECK(door->first==index);
    };
    board(origin);
    const auto start=time;
    double travelled=0.,maxError=0.;
    std::size_t switches=0;
    for (std::size_t leg=1;leg<n;++leg) {
        const auto next=(origin+leg)%n;
        CAPTURE(next);
        const auto distance=r.wrap(r.stations[next].s-centre());
        bool depart=false,arrive=false;
        for (int step=0;step<1500 && train.stopped!=int(next);++step) {
            const double arc=centre(),left=r.wrap(r.stations[next].s-arc);
            const auto pose=trains.car(train,0);
            const double dt=distance-left<430. ? .75 : std::clamp((left-430.)/33.34,.75,300.);
            advance(dt);
            const double move=r.wrap(centre()-arc);
            REQUIRE(move<=33.34*dt+.001);
            REQUIRE_FALSE(train.through);
            travelled+=move;
            if (dt>.76) continue;
            const auto now=trains.car(train,0);
            const double metres=glm::distance(pose.pos,now.pos);
            maxError=std::max(maxError,std::abs(metres-move));
            const double lateral=std::abs(line.offset(centre()));
            if (lateral<.2 || lateral>7.4) continue;
            if (left>distance*.5) depart=true;
            else arrive=true;
        }
        board(next);
        switches+=int(depart)+int(arrive);
    }
    MESSAGE("Line ",id+1,", stop ",line.firstStation+origin+1," to ",line.firstStation+(origin+n-1)%n+1,
        ", one stopping train, ",travelled*.001," km in ",(time-start)/3600.,
        " simulation hours, ",switches," switch traversals, largest position error ",maxError," m");
    CHECK(switches==2*(n-1));
    CHECK(maxError<.10);
    CHECK(std::abs(travelled-longest)<.02);
    CHECK(travelled>=4000000.);
}

// Test the generated pedestrian collision deck, including ownership at
// cell boundaries. Follow the ramp up to the platform's clear aisle, then
// walk down the aisle to the arrival marker beside the train door.
inline void approach(const town::Plan& plan,const town::LocalStation& st) {
    using Point=glm::dvec2;
    const auto& w=st.walk;
    const auto& stop=st.platform;
    const Point target(stop.arrival.x,stop.arrival.z);
    const Point aisle=target-stop.right*1.1;
    const Point top=w.from-stop.right*2.94;
    const auto lo=glm::min(glm::min(w.from,w.to),target)-12.;
    const auto hi=glm::max(glm::max(w.from,w.to),target)+12.;
    const auto a=grid::cellAt(lo.x,lo.y),b=grid::cellAt(hi.x,hi.y);
    std::vector<std::array<glm::dvec3,3>> faces;
    for (int z=a.z;z<=b.z;++z) for (int x=a.x;x<=b.x;++x) {
        std::vector<Vertex> mesh;
        gen::addRailway(mesh,plan,{x,z},0,true);
        const auto p=grid::cellOrigin({x,z});
        const auto at=[&](std::size_t i) {return glm::dvec3(mesh[i].pos)+glm::dvec3(p.x,0.,p.y);};
        for (std::size_t i=0;i+2<mesh.size();i+=3)
            faces.push_back({at(i),at(i+1),at(i+2)});
    }
    const auto flat=[](glm::dvec3 p){return Point(p.x,p.z);};
    const auto cross=[](Point p,Point q){return p.x*q.y-p.y*q.x;};
    double last=w.height,step=0.,buried=0.,lip=0.;
    gen::TerrainProbe terrain(plan.island());
    const auto walk=[&](Point from,Point to){
        const int count=std::max(1,int(std::ceil(glm::distance(from,to)/.65)));
        for (int i=1;i<=count;++i) {
            const auto p=glm::mix(from,to,double(i)/count);
            double best=-1.e6;
            for (const auto& f:faces) {
                const auto u=flat(f[1]-f[0]),v=flat(f[2]-f[0]),d=p-flat(f[0]);
                const auto area=cross(u,v);
                if (std::abs(area)<1.e-7) continue;
                const double x=cross(d,v)/area,z=cross(u,d)/area;
                if (x<-.00001 || z<-.00001 || x+z>1.00001) continue;
                const double y=f[0].y+x*(f[1].y-f[0].y)+z*(f[2].y-f[0].y);
                if (y<last+1.85) best=std::max(best,y);
            }
            step=std::max(step,std::abs(best-last));
            if (glm::distance(p,w.from)<1.9) lip=std::max(lip,std::abs(best-stop.arrival.y));
            buried=std::max(buried,terrain.height(p)-best);
            last=best;
        }
    };
    walk(w.to,w.from);
    walk(w.from,top);
    walk(top,aisle);
    walk(aisle,target);
    CHECK(lip<.02);
    CHECK(step<.24);
    CHECK(buried<.24);
    CHECK(std::abs(last-stop.arrival.y)<.035);
}

// Exercise the steepest generated path with the same collider cells and
// player controller used by gameplay. No fast travel or jumping needed.
inline void walkFromStreet(const town::Plan& plan,const town::LocalStation& st) {
    using Point=glm::dvec2;
    const auto& w=st.walk;
    const auto& stop=st.platform;
    const Point target(stop.arrival.x,stop.arrival.z);
    const auto lo=glm::min(glm::min(w.from,w.to),target)-14.;
    const auto hi=glm::max(glm::max(w.from,w.to),target)+14.;
    const auto a=grid::cellAt(lo.x,lo.y),b=grid::cellAt(hi.x,hi.y);
    phys::World world;
    for (int z=a.z;z<=b.z;++z) for (int x=a.x;x<=b.x;++x)
        world.addStatic(gen::cellColliders(plan,{x,z}));
    world.step();
    const double street=world.groundBelow(w.to.x,w.to.y,w.height+1.,w.height-2.);
    REQUIRE(std::abs(street-w.height)<.3);
    phys::Player player(world,{w.to.x,street+.03,w.to.y});
    const auto position=[&]() {const auto p=player.position(); return Point(p.x,p.z);};
    for (auto goal:{w.from,w.from-stop.right*2.94,target-stop.right*1.1,target}) {
        const int steps=300+int(std::ceil(glm::distance(position(),goal)*55.));
        for (int i=0;i<steps && glm::distance(goal,position())>.29;++i) {
            const auto dir=glm::normalize(goal-position());
            player.step({.move=glm::vec2(dir),.walk=true},phys::World::kStep);
            world.step();
        }
        INFO("goal ",goal.x,", ",goal.y," reached ",position().x,", ",position().y," at ",player.position().y);
        REQUIRE(glm::distance(goal,position())<.35);
    }
    CHECK(player.onGround());
    CHECK(std::abs(player.position().y-stop.arrival.y)<.2);
}

}
