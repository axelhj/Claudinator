#pragma once

#include "plan.hpp"
#include "gen/cell.hpp"
#include "air_travel.hpp"
#include "ridge_view.hpp"
#include "mountain_grade.hpp"
#include "province_survey.hpp"
#include "province_path.hpp"
#include "road_components.hpp"
#include "trains.hpp"

#include <doctest.h>
#include <chrono>
#include <cstdlib>
#include <tuple>

namespace province_ride {
using Point=glm::dvec2;
using Key=glm::ivec2;
namespace pv=town::province;

// A landing can be planned with one, two or four surrounding tiles.
// Compare the buildings at the shared stations in world coordinates,
// independent of the order the local plots were added to each plan.
using Placement=std::tuple<std::uint64_t,double,double,float,gen::BuildingType,
                           gen::Facility,std::uint8_t,std::uint8_t,gen::Carport>;

inline auto blocksAtStations(const town::Plan& plan,Key key) {
    std::vector<Placement> sample;
    for (const auto& site:plan.precincts()) {
        if (pv::cell(site.centre)!=key) continue;
        const auto origin=grid::cellOrigin(site.cell());
        bool owns=false;
        for (const auto& b:gen::planCell(plan,site.cell())) {
            const auto p=origin+Point(b.centre);
            if (site.seed==b.seed && gen::policeFacility(b.facility)) owns=true;
            sample.emplace_back(b.seed,p.x,p.y,b.base,b.type,b.facility,b.apartments,b.rowFloors,b.carport);
        }
        CAPTURE(site.seed);
        CHECK(owns);
    }
    std::sort(sample.begin(),sample.end());
    return sample;
}

inline auto roadSample(const town::Plan& plan,Key key) {
    std::vector<Point> sample;
    const auto& net=plan.roads();
    for (std::size_t index=0;index<net.roads.size();++index) {
        const auto& road=net.roads[index];
        if (!road.continental || road.town>=0 || road.pts.size()<2) continue;
        if (pv::cell((road.pts[0]+road.pts[1])*.5)!=key) continue;
        sample.emplace_back(road.width,road.layer);
        for (const auto& v:net.viaducts) if (v.road==index) {
            sample.emplace_back(v.s0,v.s1);
            for (double s:v.piers) sample.emplace_back(s,road.gradeAt(s));
        }
        double arc=0.;
        for (std::size_t k=0;k<road.pts.size();++k) {
            if (k) arc+=glm::distance(road.pts[k],road.pts[k-1]);
            sample.push_back(road.pts[k]);
            sample.emplace_back(arc,road.gradeAt(arc));
        }
    }
    return sample;
}

inline void structures(const town::Plan& plan) {
    const auto& net=plan.roads();
    std::size_t supports=0;
    for (const auto& deck:net.viaducts) {
        const auto& road=net.roads[deck.road];
        if (!road.continental || road.town>=0 || !deck.crossing || deck.ramp>5.) continue;
        CAPTURE(deck.road);
        REQUIRE(road.grade);
        REQUIRE(deck.s1>deck.s0);
        REQUIRE_FALSE(deck.piers.empty());
        const bool mountain=town::mountainRoad(road);
        if (mountain) CHECK(deck.s1-deck.s0<=500.);
        const auto first=deck.piers.front(),last=deck.piers.back();
        CHECK(first>=deck.s0);
        CHECK(last<=deck.s1);
        CHECK(std::is_sorted(deck.piers.begin(),deck.piers.end()));
        double widest=0.;
        for (std::size_t i=1;i<deck.piers.size();++i)
            widest=std::max(widest,deck.piers[i]-deck.piers[i-1]);
        CHECK(widest<=30.01);
        const auto mid=deck.piers[deck.piers.size()/2];
        double arc=0.;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1],b=road.pts[k];
            const auto distance=glm::distance(a,b);
            if (arc+distance>=mid) {
                const auto p=glm::mix(a,b,(mid-arc)/distance);
                CHECK(town::spanInCell(road,deck,grid::cellAt(p.x,p.y)));
                ++supports;
                break;
            }
            arc+=distance;
        }
    }
    CHECK(supports>0);
}

inline auto destinations(const town::Plan& plan,Key next) {
    std::vector<glm::dvec3> tickets;
    const auto count=plan.railway().stations.size();
    const auto& stops=plan.localRail().stations;
    for (std::size_t k=0;k<stops.size();++k) {
        const auto arrival=town::travel::arrival(plan,int(k+count),false);
        REQUIRE(arrival);
        const auto p=arrival->at;
        const auto machine=town::travel::machine(plan,p);
        CHECK(machine.station==int(k));
        CHECK(machine.line==stops[k].line);
        if (pv::cell({p.x,p.z})==next) tickets.push_back(p);
    }
    return tickets;
}

inline void remap(const town::Plan& plan,const std::vector<glm::dvec3>& tickets) {
    REQUIRE_FALSE(tickets.empty());
    for (const auto& p:tickets) {
        const auto machine=town::travel::machine(plan,p);
        REQUIRE(machine.local());
        const auto index=int(plan.railway().stations.size())+machine.station;
        const auto arrival=town::travel::arrival(plan,index,false);
        REQUIRE(arrival);
        CHECK(glm::distance(p,arrival->at)<.01);
    }
}

inline void inspect(const town::Plan& plan) {
    structures(plan);
    const auto& net=plan.roads();
    town::RoadComponents network(net);
    const auto terrain=pv::terrainBase(plan.frame());
    std::vector<town::Airfield> fields;
    const auto areas=pv::windowSurvey(terrain,plan.frame().province,fields);
    int junctions=0;
    for (const auto& s:areas) for (const auto& g:s.outlets) {
        if (s.key!=plan.frame().province) continue;
        CAPTURE(g.at.x);
        CAPTURE(g.at.y);
        const auto group=network.rootAt(g.at);
        REQUIRE(group.has_value());
        int count=0;
        double height=0.;
        for (const auto& r:net.roads) {
            if (r.pts.empty() || r.pts.front()!=g.at) continue;
            REQUIRE(r.grade);
            CHECK((r.kind==town::RoadKind::Highway)==g.highway);
            const auto inland=r.pts[1]-r.pts[0];
            CHECK(r.layer==int(inland.x+inland.y>0.));
            if (count++) CHECK(std::abs(height-r.gradeAt(0.))<.001);
            height=r.gradeAt(0.);
        }
        CHECK(count==2);
        ++junctions;
    }
    CHECK(junctions>=2);
    REQUIRE_FALSE(plan.airfields().empty());
    for (const auto& field:plan.airfields()) {
        const auto gate=network.rootAt(field.gate());
        REQUIRE(gate.has_value());
        CHECK(gate==network.rootAt(field.accessEnd()));
        bool leadsOut=false;
        for (std::size_t i=0;i<net.roads.size();++i)
            if (net.roads[i].town>=0 && network.root(i)==*gate) leadsOut=true;
        CHECK(leadsOut);
    }
    CHECK_FALSE(plan.railway().empty());
    REQUIRE_FALSE(plan.localRail().lines.empty());
    bool connects=false;
    for (const auto& line:plan.localRail().lines) {
        const auto& r=line.route;
        CHECK(line.regional());
        REQUIRE(r.stations.size()>=2);
        CHECK(r.stations.size()%2==0);
        for (const auto& stop:r.stations) if (stop.town!=r.stations.front().town) connects=true;
        REQUIRE(r.height.size()==r.pts.size());
        double maxGrade=0.,minCos=1.;
        for (std::size_t k=0;k<r.pts.size();++k) {
            const auto next=r.next(k);
            maxGrade=std::max(maxGrade,std::abs(r.height[k]-r.height[next])/r.step);
            minCos=std::min(minCos,glm::dot(r.normalAt(k),r.normalAt(next)));
        }
        CHECK(maxGrade<.047);
        CHECK(minCos>.990);
        for (std::size_t i=0;i<r.stations.size();++i) {
            const auto& st=plan.localRail().stations[line.firstStation+i];
            const auto& walk=st.walk;
            REQUIRE(walk.road>=0);
            CHECK(network.rootAt(walk.to)==network.root(walk.road));
            CHECK(std::abs(st.platform.arrival.y-walk.height)<.18*glm::distance(walk.from,walk.to));
            CHECK(std::abs(line.offset(st.s))>7.5);
            CHECK(std::abs(line.offset(st.s-330.))<.01);
            CHECK(std::abs(line.offset(st.s+330.))<.01);
            for (double t:{.25,.5,.75,.95}) CHECK(plan.nearRail(glm::mix(walk.from,walk.to,t),.05));
        }
    }
    CHECK(connects);
}
}

TEST_CASE("province: a port road can leave a short public street without crossing the market") {
    using namespace province_ride;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,Point) { return 12.; });
    const Point origin(0.),gate(179.,0.),port(-18700.,-700.);
    pv::Sketch area{{0,0},10,.5,{{7,origin,5000,gate,0}},{},{}};
    const std::vector<town::Airfield> fields;
    const pv::Survey survey(land,area,fields);
    CHECK_FALSE(survey.dry(gate,port,16.,100.));
    CHECK(survey.dry(gate,Point(330.,0.),16.,100.));
    const auto path=survey.route(gate,port,16.);
    REQUIRE(path.size()>=3);
    CHECK(path.front()==gate);
    CHECK(path.back()==port);
    for (std::size_t k=1;k<path.size();++k)
        CHECK(town::segmentDistance(origin,path[k-1],path[k])>=178.);
}

TEST_CASE("province: stable road grades and through trains across a rolling window" * doctest::test_suite("full")) {
    using namespace province_ride;
    const auto frame=town::planet(42)[0];
    const Key first(-10,2),second(-10,3);
    std::vector<Point> road,departing;
    std::vector<glm::dvec3> tickets;
    Trains::Rider rider;
    double height=0.,speed=0.;
    const double time=38120.;
    {
        const town::Plan plan(pv::window(frame,first));
        inspect(plan);
        tickets=destinations(plan,second);
        road=roadSample(plan,second);
        departing=roadSample(plan,first);
        REQUIRE_FALSE(road.empty());
        const auto border=pv::centre(first).y+pv::span*.5+2400.;
        bool found=false;
        for (const auto& line:plan.localRail().lines) {
            const auto& r=line.route;
            for (std::size_t i=0;i<r.pts.size();++i) {
                const auto p=r.pts[i];
                if (std::abs(p.y-border)>15. || pv::cell(p)!=second || r.normalAt(i).x>-.99) continue;
                rider={p,r.dir(i*r.step),true,false};
                found=true;
                break;
            }
            if (found) break;
        }
        REQUIRE(found);
        Trains trains(plan.railway(),&plan.localRail());
        const int train=trains.resume(rider,time);
        REQUIRE(train>=0);
        rider=trains.rider(train);
        const auto& t=trains.trains()[train];
        height=trains.car(t,0).pos.y;
        speed=t.speed;
        CHECK(speed>10.);
    }
    const town::Plan plan(pv::window(frame,second));
    inspect(plan);
    remap(plan,tickets);
    const auto overlap=roadSample(plan,second);
    REQUIRE(road.size()==overlap.size());
    CHECK(std::equal(road.begin(),road.end(),overlap.begin()));
    const auto outer=roadSample(plan,first);
    REQUIRE(departing.size()==outer.size());
    CHECK(std::equal(departing.begin(),departing.end(),outer.begin()));
    Trains trains(plan.railway(),&plan.localRail());
    const int resumed=trains.resume(rider,time);
    REQUIRE(resumed>=0);
    const auto& t=trains.trains()[resumed];
    CHECK(glm::distance(rider.centre,trains.rider(resumed).centre)<.01);
    CHECK(std::abs(t.speed-speed)<.02);
    CHECK(std::abs(trains.car(t,0).pos.y-height)<.01);
    trains.update(time+1.);
    CHECK(glm::distance(rider.centre,trains.rider(resumed).centre)>10.);
    rider.limited=true;
    const int limited=trains.resume(rider,time);
    REQUIRE(limited>=0);
    CHECK(trains.rider(limited).limited);
    CHECK(glm::distance(rider.centre,trains.rider(limited).centre)<.01);
    CHECK(trains.resume({Point(0.),Point(0.,1.),true,false},time+1.)<0);
}

TEST_CASE("province: an express reservation keeps a scenic pass in place on arrival" * doctest::test_suite("full")) {
    using namespace province_ride;
    const auto frame=pv::startingWindow(town::planet(42)[0]);
    std::vector<Point> survey;
    Key next;
    Point target;
    {
        const town::Plan plan(frame);
        const auto view=views::ridgePassView({"ridge-summit",{},{}},plan);
        next=pv::cell({view.pos.x,view.pos.z});
        target={view.target.x,view.target.z};
        REQUIRE(next!=frame.province);
        survey=roadSample(plan,next);
        REQUIRE_FALSE(survey.empty());
    }
    const town::Plan plan(pv::window(frame,next));
    const auto after=roadSample(plan,next);
    REQUIRE(after.size()==survey.size());
    CHECK(std::equal(survey.begin(),survey.end(),after.begin()));
    double distance=1.e10;
    for (const auto& road:plan.roads().roads) if (town::engineeredPass(road))
        for (std::size_t k=1;k<road.pts.size();++k)
            distance=std::min(distance,town::segmentDistance(target,road.pts[k-1],road.pts[k]));
    CHECK(distance<.5);
}

TEST_CASE("province: landings at a tile centre, side and corner agree on roads and serve graded trains"
          * doctest::test_suite("full")) {
    using namespace province_ride;
    const auto frame=pv::startingWindow(town::planet(42)[0]);
    const auto centre=pv::centre(frame.province);
    std::vector<Point> reference;
    std::vector<Placement> blocks;
    const bool every=std::getenv("TOWN_WINDOW_RIDES")!=nullptr;
    for (Key delta:{Key(0,0),Key(1,0),Key(1,1),Key(-1,0),Key(0,1),Key(0,-1),
                   Key(-1,1),Key(-1,-1),Key(1,-1)}) {
        const auto f=pv::around(frame,centre+Point(delta)*(.5*pv::span-21000.));
        const auto extent=pv::last(f)-pv::first(f)+1;
        const int tiles=extent.x*extent.y;
        CAPTURE(delta.x); CAPTURE(delta.y); CAPTURE(tiles);
        REQUIRE(tiles==(1+std::abs(delta.x))*(1+std::abs(delta.y)));
        const auto begin=std::chrono::steady_clock::now();
        const town::Plan plan(f);
        const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        const auto& rail=plan.localRail();
        MESSAGE("Landing tiles "<<tiles<<", roads "<<plan.roads().roads.size()
                <<", plots "<<plan.plots().size()<<", local rail services "<<rail.lines.size()
                <<", planning time "<<ms<<" ms");
        auto city=blocksAtStations(plan,frame.province);
        REQUIRE_FALSE(city.empty());
        if (blocks.empty()) blocks=std::move(city);
        else CHECK(bool(city==blocks));
        auto sample=roadSample(plan,frame.province);
        REQUIRE_FALSE(sample.empty());
        if (reference.empty()) reference=std::move(sample);
        else {
            CHECK(sample.size()==reference.size());
            CHECK(bool(sample==reference));
        }
        REQUIRE_FALSE(plan.railway().empty());
        REQUIRE_FALSE(rail.lines.empty());
        town::RoadComponents network(plan.roads());
        for (const auto& line:rail.lines) {
            const auto& r=line.route;
            REQUIRE(line.regional());
            REQUIRE(r.stations.size()>=2);
            REQUIRE(r.height.size()==r.pts.size());
            REQUIRE(r.ground.size()==r.pts.size());
            REQUIRE(r.bridge.size()==r.pts.size());
            double pitch=0.;
            for (std::size_t k=0;k<r.pts.size();++k)
                pitch=std::max(pitch,std::abs(r.height[k]-r.height[r.next(k)])/r.step);
            CHECK(pitch<.047);
            for (std::size_t i=0;i<r.stations.size();++i) {
                const auto& stop=rail.stations[line.firstStation+i];
                REQUIRE(stop.walk.road>=0);
                CHECK(network.rootAt(stop.walk.to)==network.root(stop.walk.road));
            }
        }
        if (!every && tiles==4) break;
    }
}
