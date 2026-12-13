#include "mesh_checks.hpp"
#include "shared_plan.hpp"

#include "gen/train.hpp"
#include "trains.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>

TEST_CASE("trains: car meshes are valid and closed") {
    for (const auto& mesh : {gen::trainHead(), gen::trainCar(false), gen::trainCar(true)}) {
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
