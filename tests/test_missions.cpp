#include "missions/mission.hpp"

#include <doctest.h>

using namespace missions;

namespace {

Mission checkpoints() {
    Mission m;
    m.points = {{0, 100}, {100, 100}, {100, 0}};
    return m;
}

Status at(glm::dvec2 p, Seat vehicle = 17u) {
    Status s;
    s.at = p;
    s.vehicle = vehicle;
    return s;
}

}              

TEST_CASE("missions: a checkpoint run waits, then passes its points in order") {
    Run r(checkpoints());
    r.update(at({0, 100}), 0.1f);                     
    CHECK(r.state() == State::Waiting);
    CHECK_FALSE(r.target());
    r.accept(17u);
    CHECK(r.state() == State::Active);
    CHECK(*r.target() == glm::dvec2(0, 100));
    r.update(at({100, 0}), 0.1f);                                    
    CHECK(r.next() == 0);
    r.update(at({3, 103}), 0.1f);                  
    CHECK(r.next() == 1);
    r.update(at({100, 100}), 0.1f);
    r.update(at({100, 0}), 0.1f);
    CHECK(r.state() == State::Passed);
    CHECK_FALSE(r.target());
    r.quit();                     
    CHECK(r.state() == State::Passed);
}

TEST_CASE("missions: the timer, quitting") {
    Mission m = checkpoints();
    m.time = 10.0f;
    Run r(m);
    r.accept(17u);
    CHECK(r.timeLeft() == doctest::Approx(10.0f));
    for (int i = 0; i < 99; ++i) r.update(at({50, 50}), 0.1f);
    CHECK(r.state() == State::Active);
    r.update(at({50, 50}), 0.2f);
    CHECK(r.state() == State::Failed);
    CHECK(r.fail() == Fail::Time);
    CHECK(r.timeLeft() == 0.0f);

    Run q(checkpoints());
    q.accept(17u);
    q.quit();
    CHECK(q.fail() == Fail::Quit);
    Run b(checkpoints());
    b.fail(Fail::BlewUp);                            
    CHECK(b.state() == State::Waiting);
    b.accept(17u);
    b.fail(Fail::BlewUp);
    CHECK(b.state() == State::Failed);
    CHECK(b.fail() == Fail::BlewUp);
}

TEST_CASE("missions: a delivery carries after the pick-up; a kept car fails only once carried") {
    Mission m;
    m.kind = Kind::Delivery;
    m.condition = Condition::KeepCar;
    m.points = {{0, 0}, {2000, 0}};
    Run r(m);
    r.accept(17u);
    Status wrecked = at({500, 0});
    wrecked.wrecked = true;                                              
    r.update(wrecked, 0.1f);
    CHECK(r.state() == State::Active);
    r.update(at({0, 0}), 0.1f);
    CHECK(r.carrying());
    r.update(wrecked, 0.1f);
    CHECK(r.fail() == Fail::Wrecked);
}

TEST_CASE("missions: a chaser that catches the player fails the run") {
    Mission m = checkpoints();
    m.condition = Condition::Chaser;
    Run r(m);
    r.accept(17u);
    Status s = at({0, 100});
    r.update(s, 0.1f);
    s.caught = true;
    r.update(s, 0.1f);
    CHECK(r.fail() == Fail::Caught);
                                                         
    Run plain(checkpoints());
    plain.accept(17u);
    plain.update(s, 0.1f);
    CHECK(plain.state() == State::Active);
}

TEST_CASE("missions: any driver seat works, leaving or changing it fails immediately") {
    for (auto kind : {Kind::Checkpoints,Kind::Delivery,Kind::Fare}) {
        auto m = checkpoints();
        m.kind = kind;
        for (Seat seat : {Seat{0u}, Seat{83u}, Seat{0xa00004u}}) {
            Run r(m);
            CHECK_FALSE(r.accept({}));
            CHECK(r.state() == State::Waiting);
            CHECK(r.accept(seat));
            CHECK_FALSE(r.accept(9u));
            for (auto p : m.points) r.update(at(p,seat),.1f);
            CHECK(r.state() == State::Passed);
            for (Seat change : {Seat{}, Seat{145u}}) {
                Run left(m);
                CHECK(left.accept(seat));
                left.update(at(m.points[0],change),.001f);
                CHECK(left.fail() == Fail::LeftVehicle);
                CHECK(left.next() == 0);
                Run final(m);
                REQUIRE(final.accept(seat));
                final.update(at(m.points[0],seat),.1f);
                final.update(at(m.points[1],seat),.1f);
                final.update(at(m.points[2],change),.001f);
                CHECK(final.fail() == Fail::LeftVehicle);
            }
        }
    }
}

TEST_CASE("missions: series colours differ") {
    for (int a = 0; a < kSeries; ++a)
        for (int b = a + 1; b < kSeries; ++b)
            CHECK(glm::length(seriesColour(Series(a)) - seriesColour(Series(b))) > 0.3f);
}

#include "missions/generate.hpp"
#include "kerb_spacing.hpp"
#include "plan.hpp"
#include "shared_plan.hpp"
#include "road_components.hpp"

#include <set>

TEST_CASE("missions: keep routes in the home town when a larger network is disconnected") {
    town::RoadNet net;
    CHECK(connectedRoads(net).empty());
    for (int i=0;i<5;++i) {
        town::Road road;
        road.town=i<3 ? 1 : 0;
        const double x=i*100.+road.town*1000.;
        road.pts={{x,0.},{x+100.,0.}};
        net.roads.push_back(road);
    }
    const std::vector<int> home{3,4};
    CHECK(connectedRoads(net)==home);
}

TEST_CASE("missions: the contact ring has room beside alternating kerb furniture") {
    for (int i=0;i<1400;++i) {
        const double s=double(i)*.1;
        const double shift=town::clearKerbOffset(s);
        const double centre=s+shift;
        const double gap=.5*town::kStreetPitch-std::abs(std::remainder(centre,town::kStreetPitch));
        CHECK(gap>=2.6999);
        CHECK(std::abs(shift)<=2.7001);
        CHECK(std::abs(town::clearKerbOffset(centre))<.0001);
    }
}

TEST_CASE("missions: 5 x 15 per seed, deterministic, on connected roads, round their homes") {
    const town::Plan& plan = plan42();
    const std::vector<Mission> ms = generateMissions(plan);
    REQUIRE(ms.size() == std::size_t(kMissions));
    const std::vector<Mission> again = generateMissions(plan);
    const auto& roads = plan.roads().roads;
    const std::vector<int> connected = connectedRoads(plan.roads());
    std::size_t here = 0;                                                  


    town::RoadComponents networks(plan.roads());
    std::set<std::size_t> airports;
    for (const auto& a : plan.airfields())
        if (const auto root = networks.rootAt(a.gate())) airports.insert(*root);
    std::size_t homeConnected = 0;
    for (std::size_t i = 0; i < roads.size(); ++i) {
        const auto root = networks.root(i);
        if (root != networks.root(0) && airports.contains(root)) continue;
        if (plan.island().farShore(roads[i].pts.front()) >= 0.) continue;
        ++here;
        homeConnected += root == networks.root(0);
    }
    CHECK(homeConnected > here * 9 / 10);
    CHECK(connected.size() >= homeConnected);
    CHECK(std::find(connected.begin(), connected.end(), 0) != connected.end());             
                                                                                   
    const auto onRoad = [&](glm::dvec2 p) {
        for (const int i : connected) {
            const town::Road& r = roads[std::size_t(i)];
            for (std::size_t k = 1; k < r.pts.size(); ++k)
                if (town::segmentDistance(p, r.pts[k - 1], r.pts[k]) <= r.halfCorridor() + 0.01) return true;
        }
        return false;
    };
    const std::array<int, kSeries> homes = seriesHomes(plan);
    int atHome[kSeries] = {};
    for (const Mission& m : ms) {
        CAPTURE(m.id);
        const Mission& b = again[std::size_t(m.id)];
        CHECK(b.start == m.start);
        CHECK(b.points == m.points);
        CHECK(m.id / kPerSeries == int(m.series));
        CHECK(onRoad(m.start));
        for (const glm::dvec2 p : m.points) CHECK(onRoad(p));
        if (m.kind == Kind::Checkpoints) {
            CHECK(m.points.size() >= 3);
            CHECK(m.points.size() <= 6);
        } else {
            REQUIRE(m.points.size() == 2);
            const double d = glm::length(m.points[1] - m.points[0]);
            if (m.kind == Kind::Delivery) CHECK((d > 1400.0 && d < 5100.0));
            else CHECK((d > 700.0 && d < 3100.0));
        }
        CHECK((m.kind == Kind::Fare) == (m.series == Series::Taxi));
        const town::Neighbourhood& h = plan.hoods()[std::size_t(homes[std::size_t(m.series)])];
        atHome[int(m.series)] += glm::length(m.start - h.centre) < h.reach * 1.3;
        for (const Mission& o : ms)
            if (o.id < m.id) CHECK(glm::length(o.start - m.start) > 19.0);
    }
    for (int s = 0; s < kSeries; ++s) CHECK(atHome[s] >= 9);
    std::set<int> distinct(homes.begin(), homes.end());
    CHECK(distinct.size() == 4);                                
                                              
    int kept = 0, chased = 0, timed = 0;
    for (const Mission& m : ms) {
        if (m.kind != Kind::Delivery) continue;
        kept += m.condition == Condition::KeepCar;
        chased += m.condition == Condition::Chaser;
        timed += m.time > 0.0f;
    }
    CHECK(kept >= 4);
    CHECK(chased >= 4);
    CHECK(timed >= 4);
}

#include "missions/progress.hpp"

#include <filesystem>
#include <fstream>

TEST_CASE("missions: progress is kept per seed in a file, with the percentage and the trophy") {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "town_missions_test.sqlite3";
    std::filesystem::remove(file);
    {
        Progress p(file);                
        CHECK(p.percent(42) == 0.0f);
        p.pass(42, 0);
        p.pass(42, 74);
        p.pass(42, 74);         
        p.pass(42, 75);                    
        p.pass(4294967295ull, 3);
        CHECK(p.count(42) == 2);
        CHECK_FALSE(p.trophy(42));
    }
    {
        Progress p(file);
        CHECK(p.passed(42, 0));
        CHECK(p.passed(42, 74));
        CHECK_FALSE(p.passed(42, 1));
        CHECK(p.passed(4294967295ull, 3));
        CHECK(p.percent(42) == doctest::Approx(200.0f / 75.0f));
        for (int id = 0; id < kMissions; ++id) p.pass(7, id);
        CHECK(p.percent(7) == doctest::Approx(100.0f));
        p.award(7);
    }
    {
        auto legacy = file;
        legacy.replace_extension(".txt");
        std::ofstream(legacy) << "garbage line\n9: 1 x 999 2\n";
        Progress p(file, 9, legacy);
        std::filesystem::remove(legacy);
        CHECK(p.trophy(7));
        CHECK_FALSE(p.trophy(42));
        CHECK(p.count(9) == 2);                              
    }
    std::filesystem::remove(file);
}

#include "missions/director.hpp"

TEST_CASE("missions: the director shows starts, runs one, and keeps it passed") {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "town_director_test.sqlite3";
    std::filesystem::remove(file);
    const town::Plan& plan = plan42();
    Director d(plan, file);
    const glm::dvec2 home = plan.hoods()[0].centre;
    const std::vector<Blip> idle = d.blips(home);
    CHECK(idle.size() == 4);                                           
    for (const Blip& b : idle) CHECK_FALSE(b.objective);
                                                                                           
    for (int s = 0; s < kSeries; ++s) {
        const int o = d.offer(Series(s));
        REQUIRE(o >= 0);
        CHECK(d.missions()[std::size_t(o)].series == Series(s));
        for (const Mission& x : d.missions())
            if (x.series == Series(s) && x.id < o) CHECK(d.progress().passed(plan.island().seed(), x.id));
    }
    const std::vector<Marker> beacons = d.markers(home);
    CHECK(beacons.size() >= 1);                               
    CHECK(beacons.size() <= 4);
    for (const Marker& m : beacons) {
        CHECK_FALSE(m.ring);
        CHECK(glm::length(glm::dvec2(m.pos.x, m.pos.z) - home) < Director::kBeaconRange);
        CHECK(m.pos.y >= plan.island().ground({m.pos.x, m.pos.z}));
    }

    const Mission& m = d.missions()[2];                                
    REQUIRE(m.kind == Kind::Checkpoints);
    CHECK_FALSE(d.start(m.id,{}));
    REQUIRE(d.start(m.id,17u));
    CHECK_FALSE(d.start(m.id,93u));
    CHECK(d.markers(home).size() == 1);
    CHECK(d.markers(home)[0].ring);
    REQUIRE(d.blips(home).size() == 1);
    CHECK(d.blips(home)[0].objective);
    for (const glm::dvec2 p : m.points) {
        d.update(at(p), 0.1f);
    }
    CHECK_FALSE(d.run());
    CHECK(d.progress().passed(plan.island().seed(), m.id));
    CHECK(d.percent() > 1.0f);
    CHECK_FALSE(d.start(m.id,17u));
    CHECK(d.outcome().id == m.id);
    CHECK(d.outcome().state == State::Passed);
    CHECK(d.offer(Series::Red) == d.missions()[0].id);                                
    REQUIRE(d.start(d.offer(Series::Red),17u));
    for (const glm::dvec2 p : d.run()->mission().points) {
        d.update(at(p), 0.1f);
    }
    CHECK(d.offer(Series::Red) == d.missions()[1].id);                           

                                                                                             
    const Mission* timed = nullptr;
    for (const Mission& x : d.missions())
        if (x.kind == Kind::Checkpoints && x.time > 0.0f && x.id != m.id) timed = &x;
    REQUIRE(timed);
    REQUIRE(d.start(timed->id,17u));
    Status s = at(timed->start);
    for (float t = 0.0f; t < timed->time + 1.0f && d.run(); t += 0.5f) d.update(s, 0.5f);
    CHECK_FALSE(d.run());
    CHECK(d.outcome().state == State::Failed);
    CHECK(d.outcome().fail == Fail::Time);
    d.update(s, 3.0f);
    CHECK(d.outcome().age == doctest::Approx(3.0f));
    REQUIRE(d.start(timed->id,17u));
    d.quit();
    CHECK_FALSE(d.run());
    CHECK(d.outcome().fail == Fail::Quit);
    CHECK_FALSE(d.progress().passed(plan.island().seed(), timed->id));

                                                                                      
    const int fare = d.nextFare();
    REQUIRE(fare == kMissions - kPerSeries);
    const Mission& f = d.missions()[std::size_t(fare)];
    const auto hasFare = [&](const std::vector<Marker>& ms) {
        return std::any_of(ms.begin(), ms.end(), [&](const Marker& x) { return glm::length(glm::dvec2(x.pos.x, x.pos.z) - f.start) < 0.1; });
    };
    CHECK_FALSE(hasFare(d.markers(f.start)));
    CHECK(hasFare(d.markers(f.start, true)));
    const std::vector<Blip> fb = d.blips(home, true);
    CHECK(std::any_of(fb.begin(), fb.end(), [&](const Blip& b) { return b.objective && b.at == f.start; }));
    REQUIRE(d.start(fare,17u));
    Status in = at(f.start);

    d.update(in, 0.1f);                              
    REQUIRE(d.run());
    CHECK(d.run()->carrying());
    in.at = f.points[1];
    d.update(in, 0.1f);
    CHECK(d.outcome().state == State::Passed);
    CHECK(d.nextFare() == fare + 1);
    std::filesystem::remove(file);
}

TEST_CASE("the HUD tracks the road elevation of the active checkpoint") {
    Director director(plan42(),{});
    REQUIRE(director.start(2,17u));
    const auto markers=director.markers({});
    const auto blips=director.blips({});
    REQUIRE(markers.size()==1);
    REQUIRE(blips.size()==1);
    CHECK(blips.front().elevation==markers.front().pos.y);
}
