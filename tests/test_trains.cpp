#include "mesh_checks.hpp"
#include "shared_plan.hpp"
#include "regional_journeys.hpp"
#include "province_rides.hpp"

#include "gen/train.hpp"
#include "gen/platform_detail.hpp"
#include "gen/railway.hpp"
#include "trains.hpp"
#include "air_travel.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>

TEST_CASE("trains: car meshes are valid and closed") {
    for (const auto& mesh : {gen::trainHead(), gen::trainCar(false), gen::trainCar(true),
                             gen::localCab(false),gen::localCab(true)}) {
        REQUIRE_FALSE(mesh.empty());
        mesh_checks::checkValid(mesh, 0.3f);
    }
}

TEST_CASE("trains: safely spaced each way, stopping kDwell at every station, never meeting") {
    const town::Plan& plan = planOf(42);
    const town::Railway& rail = plan.railway();
    Trains trains(rail);
    for (const int dir : {1, -1}) {
        CAPTURE(dir);
        REQUIRE(trains.perDirection(dir) > 0);
        const double headway = trains.period(dir) / trains.perDirection(dir);
        CHECK(headway > 45.0);
        CHECK(std::isfinite(headway));
                                                     
        CHECK(trains.period(dir) > rail.length() / Trains::kTop + rail.stations.size() * Trains::kDwell);
    }
                                                                                               
                                                                                                
    std::vector<double> lastHead, lastSpeed;
    std::vector<double> stoppedFor(trains.trains().size(), 0.0), since(trains.trains().size(), -1.0);
    int stops = 0;
    const double dt = 0.5;
    for (double time = 0.0; time < 600.0; time += dt) {
        trains.update(time);
        const auto& ts = trains.trains();
        for (std::size_t i = 0; i < ts.size(); ++i) {
            const Trains::Train& t = ts[i];
            CHECK(t.speed <= Trains::kTop + 1e-6);
            if (!lastSpeed.empty()) {
                CHECK(std::abs(t.speed - lastSpeed[i]) <= dt * Trains::kBrake + 0.05);
                double moved = t.dir * (t.head - lastHead[i]);
                if (moved < -rail.length() * 0.5) moved += rail.length();
                CHECK(moved >= -1e-6);
                CHECK(moved <= dt * Trains::kTop + 1.0);
            }
            if (t.stopped >= 0) {
                if (stoppedFor[i] == 0.0) since[i] = time;
                stoppedFor[i] += dt;
                const town::RailStation& st = rail.stations[std::size_t(t.stopped)];
                const glm::dvec2 middle = rail.at(t.head - t.dir * Trains::kLength * 0.5);
                CHECK(glm::length(middle - rail.at(st.s)) < rail.step);
            } else if (stoppedFor[i] > 0.0) {
                if (since[i] > 0.0) {
                    CHECK(stoppedFor[i] == doctest::Approx(Trains::kDwell).epsilon(0.1));
                    ++stops;
                }
                stoppedFor[i] = 0.0;
            }
            double gap = 1e18;                                                                 
            for (std::size_t j = 0; j < ts.size(); ++j) {
                if (j == i || ts[j].dir != t.dir) continue;
                double g = t.dir * (ts[j].head - t.head);
                gap = std::min(gap, g - std::floor(g / rail.length()) * rail.length());
            }
            CHECK(gap > Trains::kLength + 50.0);
        }
        lastHead.clear(), lastSpeed.clear();
        for (const Trains::Train& t : ts) lastHead.push_back(t.head), lastSpeed.push_back(t.speed);
    }
    CHECK(stops > 20);
}

TEST_CASE("trains: cars follow the right-hand track, couple up, and a stopped train's doors reach its platform") {
    const town::Plan& plan = planOf(42);
    const town::Railway& rail = plan.railway();
    Trains trains(rail);
    bool sawStop = false;
    for (double time = 0.0; time < 400.0 && !sawStop; time += 1.0) {
        trains.update(time);
        for (std::size_t i = 0; i < trains.trains().size(); ++i) {
            const Trains::Train& t = trains.trains()[i];
            for (int c = 0; c < gen::kTrainCars; ++c) {
                const Trains::Pose p = trains.car(t, c);
                const double s = rail.arcNear({p.pos.x, p.pos.z}, 30.0);
                REQUIRE(s >= 0.0);
                                                                                                  
                                                                                                 
                                                  
                const glm::dvec2 off = glm::dvec2(p.pos.x, p.pos.z) - rail.at(s);
                CHECK(std::abs(glm::length(off) - town::kRailTrack) < 0.9);
                CHECK(glm::dot(off, rail.normal(s)) * t.dir > 0.0);                                            
                CHECK(std::abs(p.pos.y - (rail.heightAt(s) + Trains::kRailTop)) < 0.2);
                if (c + 1 < gen::kTrainCars) {                                                    
                    const Trains::Pose q = trains.car(t, c + 1);
                    const glm::vec3 fq = c + 1 == gen::kTrainCars - 1 ? -q.rot[2] : q.rot[2];
                    const glm::vec3 fp = c == gen::kTrainCars - 1 ? -p.rot[2] : p.rot[2];
                    const glm::vec3 back = glm::vec3(p.pos) - fp * (gen::kCarLength * 0.5f);
                    const glm::vec3 front = glm::vec3(q.pos) + fq * (gen::kCarLength * 0.5f);
                    CHECK(glm::distance(back, front) < gen::kCarGap + 1.2f);                         
                }
            }
            if (t.stopped >= 0) {
                sawStop = true;
                const glm::vec3 door = trains.door(int(i));
                const auto near = trains.doorNear(door, 1.0f);
                REQUIRE(near);
                CHECK(near->first == int(i));
                                                                                          
                const double s = rail.arcNear({door.x, door.z}, 30.0);
                const double out = glm::length(glm::dvec2(door.x, door.z) - rail.at(s));
                CHECK(out > town::kRailTrack + 1.6);
                CHECK(out < town::kRailTrack + 6.0);
                CHECK(door.y == doctest::Approx(rail.heightAt(s) + 0.76).epsilon(0.004));
                CHECK_FALSE(trains.hit(door + glm::vec3(0.0f, 0.9f, 0.0f), 0.3f));                       
            }
        }
    }
    CHECK(sawStop);
}

TEST_CASE("ticket machine locates the passenger on the correct local line and numbered stop") {
    const auto& plan=plan42();
    const auto& stops=plan.localRail().stations;
    REQUIRE(stops.size()>9);
    for (std::size_t i=0;i<stops.size();++i) {
        const auto arrival=town::travel::arrival(plan,int(plan.railway().stations.size()+i),false);
        REQUIRE(arrival);
        const auto here=town::travel::machine(plan,arrival->at);
        CHECK(here.station==int(i));
        CHECK(here.line==stops[i].line);
        CHECK(here.local());
    }
}

TEST_CASE("level crossings ease cars out of the rail cut and taper back to the ordinary bank") {
    terrain::Cut cut;
    cut.pts={{0.,-15.},{0.,0.},{0.,15.},{0.,30.},{0.,45.}};
    cut.floor={3.f,3.f,3.f,3.f,std::numeric_limits<float>::quiet_NaN()};
    cut.widths.assign(5,6.7f);
    cut.approaches={0,8,8,0,0};
    cut.buildIndex();
    for (double side:{-1.,1.}) {
        auto y=[&](double x,double z) { return cut.apply({x*side,z},3.82); };
        double last=y(6.,7.);
        CHECK(last==3.);
        for (int i=1;i<=180;++i) {
            const double h=y(6.+.05*i,7.);
            CHECK(h>=last);
            CHECK(h-last<=.006251);
            last=h;
        }
        CHECK(last==doctest::Approx(3.82));
        CHECK(y(7.5,30.)==doctest::Approx(3.+.8/1.5));
        CHECK(y(12.,22.5)>y(12.,7.));
    }
}

TEST_CASE("regional rail reaches villages, transfers to the express and grades crossings") {
    const auto& plan=plan42();
    const auto& rail=plan.localRail();
    REQUIRE_FALSE(rail.lines.empty());
    std::size_t villages=0,transfers=0,remote=0,crossings=0,bridges=0;
    double km=0.,steepest=0.;
    for (const auto& line:rail.lines) {
        const auto& r=line.route;
        REQUIRE(r.stations.size()>=2);
        REQUIRE(r.pts.size()==r.height.size());
        REQUIRE(r.pts.size()==r.bridge.size());
        REQUIRE(r.pts.size()==line.crossing.size());
        km+=r.length()*.001;
        for (std::size_t i=0;i<r.pts.size();++i) {
            steepest=std::max(steepest,std::abs(double(r.height[i]-r.height[r.next(i)]))/r.step);
            bridges+=r.bridge[i]>0;
        }
        for (const auto& x:line.signs) {
            ++crossings;
            const auto s=r.arcNear(x.centre);
            REQUIRE(s>=0.);
            CHECK(std::abs(r.heightAt(s)+Trains::kRailTop-x.height)<.07);
        }
    }
    for (const auto& st:rail.stations) {
        const auto& r=rail.lines[st.line].route;
        const auto p=r.at(st.s);
        CHECK(plan.nearRail(p,.5));
        CHECK(std::abs(r.heightAt(st.s)+town::kPlatformUp-st.platform.arrival.y)<.01);
        CHECK(glm::distance(st.platform.arrival,st.platform.machine)<2.);
        remote+=glm::length(p)>100000.;
        if (st.town>=0 && plan.towns()[st.town].village) {
            ++villages;
            CHECK(glm::distance(p,plan.towns()[st.town].centre)<1200.);
        }
        if (st.interchange) {
            ++transfers;
            const auto& other=plan.railway();
            REQUIRE(st.express>=0);
            REQUIRE(std::size_t(st.express)<other.stations.size());
            CHECK(glm::distance(p,other.at(other.stations[st.express].s))<45.);
        }
    }
    MESSAGE(rail.lines.size()," local circuits, ",km," km, ",rail.stations.size()," stops, ",
            villages," villages, ",transfers," interchanges, ",remote," stops beyond 100 km, ",
            crossings," level crossings, ",bridges," bridge segments, max grade ",100.*steepest,"%");
    CHECK(km>95.);
    CHECK(steepest<.047);
    CHECK(villages>5);
    CHECK(transfers>0);
    CHECK(remote>0);
    CHECK(crossings>0);
    CHECK(bridges>0);
}

TEST_CASE("local multiple units have boarding doors on the platform and clear the whole station") {
    for (bool cab:{false,true}) mesh_checks::checkValid(gen::localCab(cab),.3f);
    const auto& plan=plan42();
    const auto& rail=plan.localRail();
    Trains trains(plan.railway(),&rail);
    REQUIRE_FALSE(rail.lines.empty());
    std::size_t present=0;
    for (std::size_t i=0;i<trains.trains().size();++i) {
        const auto& t=trains.trains()[i];
        if (t.line<0 || t.stopped!=0) continue;
        ++present;
        const auto& line=rail.lines[t.line];
        const auto& st=rail.stations[line.firstStation];
        CHECK(t.cars()==2);
        CHECK(t.speed==0.);
        const auto front=trains.car(t,0),rear=trains.car(t,1);
        CHECK(glm::distance(front.pos,rear.pos)==doctest::Approx(gen::kCarLength+gen::kCarGap).epsilon(.003));
        REQUIRE(trains.doorNear(glm::vec3(st.platform.arrival),4.f));
        const auto door=trains.door(int(i));
        const auto delta=glm::dvec2(door.x,door.z)-line.route.at(st.s);
        CHECK(glm::dot(delta,st.platform.right)>1.65);
        CHECK(std::abs(door.y-st.platform.arrival.y)<.06);
        std::vector<TrainDraw> draws;
        trains.draws(front.pos,160.,draws,int(i));
        CHECK(std::any_of(draws.begin(),draws.end(),[](auto& d){return d.local && d.cockpit;}));
    }
    CHECK(present==rail.lines.size());
    const auto& p=rail.stations.front().platform;
    const auto cell=grid::cellAt(p.arrival.x,p.arrival.z);
    for (bool collision:{true,false}) {
        std::vector<Vertex> mesh;
        gen::addRailway(mesh,plan,cell,0,collision);
        mesh_checks::checkValid(mesh,.3f);
    }
    for (double t=1.;t<240.;t+=.8) {
        trains.update(t);
        for (const auto& train:trains.trains()) if (train.line>=0) {
            CHECK(train.speed<=33.34);
            CHECK(std::isfinite(train.head));
            if (train.stopped>=0) {
                const auto& r=rail.lines[train.line].route;
                CHECK(glm::distance(r.at(train.head-train.length()*.5),r.at(r.stations[train.stopped].s))<.01);
            }
        }
    }
}

TEST_CASE("platform furniture clears boarding paths and transfer ramps at all distances") {
    for(bool junction:{false,true}) {
        int near=0;
        for(int lod:{0,1,2}) for(bool collision:{false,true}) {
            int boxes=0,lights=0;
            gen::station::shelter([&](Surface s,float x,float y,float z,float w,float h,float d) {
                ++boxes;
                lights+=s.material==Material::Lamp;
                REQUIRE(std::min({w,h,d})>0.f);
                // Between the white line and the ticket machine. The entire
                // transfer opens on the back of the platform at z=27.
                if(y+h>.08f && y-h<2.1f) {
                    CHECK(x-w>4.25f);
                    CHECK(std::abs(z-27.f)-d>1.55f);
                    CHECK(std::abs(z)-d>1.25f);
                }
            },junction ? 17.f : 5.2f,junction,3,lod,collision);
            if(!lod && !collision) {
                near=boxes;
                CHECK(lights>=2);
                CHECK(boxes<180);
            } else CHECK(boxes<near);
            if(collision) {
                CHECK(boxes==4);
                CHECK(lights==0);
            }
        }
    }
    std::vector<Vertex> clock;
    MeshBuilder m(clock);
    gen::station::clock(m,{0,2.536f,0},{.6f,0,-.8f});
    mesh_checks::checkValid(clock,.3f);
    CHECK(std::all_of(clock.begin(),clock.end(),[](auto& v){return v.pos.y>2.18f && v.pos.y<2.9f;}));
}
