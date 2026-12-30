#pragma once

#include "gen/railway.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"
#include "site_clearance.hpp"
#include "trains.hpp"
#include "regional_ride.hpp"
#include "regional_service.hpp"

#include <doctest.h>
#include <algorithm>

TEST_CASE("regional rail retries a remote bend without losing village stations") {
    using namespace town::regional::running;
    const Anchor left{{-36194.,0.},{1.,0.},7},right{{65000.,0.},{1.,0.},9};
    std::vector<Anchor> candidates{left,right};
    auto alternate=left;
    alternate.side=-1;
    candidates.push_back(alternate);
    Guide path;
    path.stops={{0,left},{150,right}};
    // Chart 3, seed 50 had a sharp bend 36 km from the closest station.
    // Repeatedly deleting the closest station never shifted that bend.
    CHECK_FALSE(rejectStop(candidates,path,{0.,0.}));
    REQUIRE(candidates.size()==3);
    CHECK(rejectStop(candidates,path,left.p+Point(750.,0.)));
    REQUIRE(candidates.size()==1);
    CHECK(candidates.front().town==right.town);
}

TEST_CASE("regional running track reaches village streets and carries both services" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42).front());
    const auto& rail=plan.localRail();
    const auto line=std::find_if(rail.lines.begin(),rail.lines.end(),[](const auto& l){return l.regional();});
    REQUIRE(line!=rail.lines.end());
    const auto id=int(line-rail.lines.begin());
    const auto& r=line->route;
    const auto n=r.pts.size();
    REQUIRE(r.stations.size()>=12);
    REQUIRE(line->mainOffset.size()==n);
    REQUIRE(r.height.size()==n);
    REQUIRE(r.bridge.size()==n);
    CHECK(r.length()>4000000.);
    CHECK(r.length()<4060000.);

    double longestTrip=0.,longestGap=0.,maxGrade=0.,worstWalk=0.;
    std::size_t steepest=0;
    std::size_t blocked=0,spans=0;
    const town::SiteClearance mask(plan.airfields(),plan.harbours(),45.);
    for (std::size_t i=0;i<n;++i) {
        const auto p=r.pts[i];
        blocked+=mask.blocked(p,38.,38.) || plan.metro().tile(town::layoutAt(p));
        maxGrade=std::max(maxGrade,std::abs(double(r.height[i]-r.height[r.next(i)]))/r.step);
        spans+=r.bridge[i]>0;
    }
    CHECK(maxGrade<.047);
    CHECK(blocked==0);
    CHECK(spans>0);
    for (std::size_t i=0;i<r.stations.size();++i) {
        const auto& st=rail.stations[line->firstStation+i];
        const auto& walk=st.walk;
        CAPTURE(i);
        REQUIRE(st.line==id);
        REQUIRE(st.town>=0);
        const auto& town=plan.towns()[st.town];
        CHECK(town.village);
        CHECK(glm::distance(r.at(st.s),town.centre)<900.);
        REQUIRE(walk.road>=0);
        CHECK(plan.roadHasAccess(walk.road));
        const auto& road=plan.roads().roads[walk.road];
        CHECK(road.town==st.town);
        CHECK(glm::distance(walk.to,town.villageEntry)<.01);
        CHECK(std::min(glm::distance(road.pts.front(),walk.to),glm::distance(road.pts.back(),walk.to))<.5);
        CHECK(std::abs(walk.height-st.platform.arrival.y)<glm::distance(walk.from,walk.to)*.18);
        for (double t:{0.,.25,.5,.75,1.}) CHECK(plan.nearRail(glm::mix(walk.from,walk.to,t),.05));
        const auto slope=std::abs(walk.height-st.platform.arrival.y)/glm::distance(walk.from,walk.to);
        if (slope>worstWalk) worstWalk=slope,steepest=i;
        rail_trip_checks::approach(plan,st);
        CHECK(std::abs(line->offset(st.s))>7.5);
        CHECK(std::abs(line->offset(st.s-330.))<.01);
        CHECK(std::abs(line->offset(st.s+330.))<.01);
        const auto next=(i+1)%r.stations.size();
        longestGap=std::max(longestGap,r.wrap(r.stations[next].s-st.s));
        for (const auto& dest:r.stations)
            if (dest.town!=st.town) longestTrip=std::max(longestTrip,r.wrap(dest.s-st.s));
    }
    rail_trip_checks::walkFromStreet(plan,rail.stations[line->firstStation+steepest]);
    CHECK(longestTrip>=4000000.);
    CHECK(longestGap<1300000.);
    MESSAGE((r.length()/1000.)," km, ",r.stations.size()," connected villages, longest single ride ",
            (longestTrip/1000.)," km, largest interval ",(longestGap/1000.)," km, ",line->signs.size(),
            " level crossings, ",spans," bridge samples, max grade ",(100.*maxGrade),"%");

    Trains trains(plan.railway(),&rail);
    const auto& first=rail.stations[line->firstStation];
    const auto door=trains.doorNear(glm::vec3(first.platform.arrival),4.f);
    REQUIRE(door);
    CHECK(trains.trains()[door->first].line==id);
    double closest=1.e7,worstError=0.,fastest=0.;
    std::size_t passes=0,stops=0,turnouts=0;
    for (double time=0.;time<197.;time+=1.) {
        trains.update(time);
        std::vector<double> heads;
        for (const auto& t:trains.trains()) if (t.line==id) {
            heads.push_back(t.head);
            fastest=std::max(fastest,t.speed);
            stops+=t.stopped>=0;
            if (!t.through) continue;
            const double arc=t.head-gen::kCarLength*.5;
            const auto displacement=std::abs(line->offset(arc));
            if (displacement<.2) continue;
            if (displacement<7.5) ++turnouts;
            const auto pose=trains.car(t,0);
            const auto p=glm::dvec2(pose.pos.x,pose.pos.z);
            const auto onMain=r.at(arc)+r.normal(arc)*line->offset(arc);
            worstError=std::max(worstError,glm::distance(p,onMain));
            CHECK(t.stopped<0);
            CHECK(t.speed>1.);
            ++passes;
        }
        REQUIRE(heads.size()>=300);
        std::sort(heads.begin(),heads.end());
        for (std::size_t i=0;i<heads.size();++i)
            closest=std::min(closest,r.wrap(heads[(i+1)%heads.size()]-heads[i]));
    }
    CHECK(stops>0);
    CHECK(passes>turnouts);
    CHECK(turnouts>0);
    CHECK(worstError<.06);
    CHECK(closest>100.);
    CHECK(fastest<=33.34);
    MESSAGE(passes," through-car samples, minimum head spacing ",closest," m, lateral error ",worstError," m");

    rail_trip_checks::journey(trains,rail,id,longestTrip);
    REQUIRE_FALSE(line->signs.empty());
    const auto& crossing=line->signs.front();
    const auto arc=r.arcNear(crossing.centre,3.);
    REQUIRE(arc>=0.);
    const auto start=r.pts[std::size_t(arc/r.step)%n];
    const auto cell=grid::cellAt(start.x,start.y);
    std::vector<Vertex> apron;
    gen::addRailway(apron,plan,cell,0,false);
    mesh_checks::checkValid(apron,.3f);
    const auto panel=[&](const Vertex& v) {
        const auto p=grid::cellOrigin(cell)+glm::dvec2(v.pos.x,v.pos.z);
        return v.material==std::uint32_t(Material::Rubber) && glm::distance(p,crossing.centre)<5.
            && std::abs(v.pos.y-crossing.height)<.04;
    };
    CHECK(std::count_if(apron.begin(),apron.end(),panel)>=6);

    for (double s:{first.s,first.s+175.,first.s-217.}) {
        const auto p=r.at(s);
        const auto cell=grid::cellAt(p.x,p.y);
        for (bool collision:{true,false}) {
            std::vector<Vertex> mesh;
            gen::addRailway(mesh,plan,cell,0,collision);
            mesh_checks::checkValid(mesh,.3f);
        }
    }
}
