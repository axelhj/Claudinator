#include "missions/mission.hpp"

#include <doctest.h>

using namespace missions;

namespace {

Mission checkpoints() {
    Mission m;
    m.points = {{0, 100}, {100, 100}, {100, 0}};
    return m;
}

Status at(glm::dvec2 p, bool taxi = false) {
    Status s;
    s.at = p;
    s.taxi = taxi;
    return s;
}

}  // namespace

TEST_CASE("missions: a checkpoint run waits, then passes its points in order") {
    Run r(checkpoints());
    r.update(at({0, 100}), 0.1f);  // not accepted yet
    CHECK(r.state() == State::Waiting);
    CHECK_FALSE(r.target());
    r.accept();
    CHECK(r.state() == State::Active);
    CHECK(*r.target() == glm::dvec2(0, 100));
    r.update(at({100, 0}), 0.1f);  // the last one first: not counted
    CHECK(r.next() == 0);
    r.update(at({3, 103}), 0.1f);  // within kReach
    CHECK(r.next() == 1);
    r.update(at({100, 100}), 0.1f);
    r.update(at({100, 0}), 0.1f);
    CHECK(r.state() == State::Passed);
    CHECK_FALSE(r.target());
    r.quit();  // too late to quit
    CHECK(r.state() == State::Passed);
}

TEST_CASE("missions: the timer, quitting") {
    Mission m = checkpoints();
    m.time = 10.0f;
    Run r(m);
    r.accept();
    CHECK(r.timeLeft() == doctest::Approx(10.0f));
    for (int i = 0; i < 99; ++i) r.update(at({50, 50}), 0.1f);
    CHECK(r.state() == State::Active);
    r.update(at({50, 50}), 0.2f);
    CHECK(r.state() == State::Failed);
    CHECK(r.fail() == Fail::Time);
    CHECK(r.timeLeft() == 0.0f);

    Run q(checkpoints());
    q.accept();
    q.quit();
    CHECK(q.fail() == Fail::Quit);
}

TEST_CASE("missions: a delivery carries after the pick-up; a kept car fails only once carried") {
    Mission m;
    m.kind = Kind::Delivery;
    m.condition = Condition::KeepCar;
    m.points = {{0, 0}, {2000, 0}};
    Run r(m);
    r.accept();
    Status wrecked = at({500, 0});
    wrecked.wrecked = true;  // a wreck before the pick-up does not count
    r.update(wrecked, 0.1f);
    CHECK(r.state() == State::Active);
    r.update(at({0, 0}), 0.1f);
    CHECK_FALSE(r.carrying());  // on foot: the package goes only into a car
    Status driving = at({0, 0});
    driving.driving = true;
    r.update(driving, 0.1f);
    CHECK(r.carrying());
    r.update(at({2000, 0}), 0.1f);
    CHECK(r.state() == State::Active);  // delivered only in the kept car
    r.update(wrecked, 0.1f);
    CHECK(r.fail() == Fail::Wrecked);
}

TEST_CASE("missions: a chaser that catches the player fails the run") {
    Mission m = checkpoints();
    m.condition = Condition::Chaser;
    Run r(m);
    r.accept();
    Status s = at({0, 100});
    r.update(s, 0.1f);
    s.caught = true;
    r.update(s, 0.1f);
    CHECK(r.fail() == Fail::Caught);
    // Without the condition, being caught means nothing.
    Run plain(checkpoints());
    plain.accept();
    plain.update(s, 0.1f);
    CHECK(plain.state() == State::Active);
}

TEST_CASE("missions: a fare needs the taxi, and waits a while for its driver") {
    Mission m;
    m.kind = Kind::Fare;
    m.series = Series::Taxi;
    m.points = {{0, 0}, {1500, 0}};
    Run r(m);
    r.accept();
    r.update(at({0, 0}), 0.1f);  // on foot at the pick-up: the fare does not get in
    CHECK(r.next() == 0);
    r.update(at({0, 0}, true), 0.1f);
    CHECK(r.carrying());
    for (int i = 0; i < 40; ++i) r.update(at({700, 0}), 0.1f);  // 4 s out of the taxi
    CHECK(r.state() == State::Active);
    r.update(at({1500, 0}, true), 0.1f);
    CHECK(r.state() == State::Passed);

    Run left(m);
    left.accept();
    for (int i = 0; i < 60; ++i) left.update(at({700, 0}), 0.1f);
    CHECK(left.fail() == Fail::LeftTaxi);
}

TEST_CASE("missions: series colours differ") {
    for (int a = 0; a < kSeries; ++a)
        for (int b = a + 1; b < kSeries; ++b)
            CHECK(glm::length(seriesColour(Series(a)) - seriesColour(Series(b))) > 0.3f);
}

#include "missions/generate.hpp"
#include "plan.hpp"

#include <set>

TEST_CASE("missions: 5 x 15 per seed, deterministic, on connected roads, round their homes") {
    const town::Plan plan(42);
    const std::vector<Mission> ms = generateMissions(plan);
    REQUIRE(ms.size() == std::size_t(kMissions));
    const std::vector<Mission> again = generateMissions(plan);
    const auto& roads = plan.roads().roads;
    const std::vector<int> connected = connectedRoads(plan.roads());
    CHECK(connected.size() > roads.size() * 9 / 10);
    CHECK(std::find(connected.begin(), connected.end(), 0) != connected.end());  // the ring
    // On one of the connected roads (the carriageway, or a giver on its sidewalk).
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
    CHECK(distinct.size() == 4);  // Red and Taxi share downtown
    // Deliveries come in every crime flavour.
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
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "town_missions_test.txt";
    std::filesystem::remove(file);
    {
        Progress p(file);  // no file yet
        CHECK(p.percent(42) == 0.0f);
        p.pass(42, 0);
        p.pass(42, 74);
        p.pass(42, 74);  // once
        p.pass(42, 75);  // no such mission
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
        std::ofstream(file, std::ios::app) << "garbage line\n9: 1 x 999 2\n";
        Progress p(file);
        CHECK(p.trophy(7));
        CHECK_FALSE(p.trophy(42));
        CHECK(p.count(9) == 2);  // the bad words are skipped
    }
    std::filesystem::remove(file);
}

#include "missions/director.hpp"

TEST_CASE("missions: the director shows starts, runs one, and keeps it passed") {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "town_director_test.txt";
    std::filesystem::remove(file);
    const town::Plan plan(42);
    Director d(plan, file);
    const glm::dvec2 home = plan.hoods()[0].centre;
    const std::vector<Blip> idle = d.blips(home);
    CHECK(idle.size() == 4);  // the nearest open start of each crime series
    for (const Blip& b : idle) CHECK_FALSE(b.objective);
    const std::vector<Marker> beacons = d.markers(home);
    CHECK(beacons.size() >= 5);  // Red's starts downtown
    for (const Marker& m : beacons) {
        CHECK_FALSE(m.ring);
        CHECK(glm::length(glm::dvec2(m.pos.x, m.pos.z) - home) < Director::kBeaconRange);
        CHECK(m.pos.y >= plan.island().ground({m.pos.x, m.pos.z}));
    }

    const Mission& m = d.missions()[2];  // Red's second checkpoint run
    REQUIRE(m.kind == Kind::Checkpoints);
    REQUIRE(d.start(m.id));
    CHECK(d.markers(home).size() == 1);
    CHECK(d.markers(home)[0].ring);
    REQUIRE(d.blips(home).size() == 1);
    CHECK(d.blips(home)[0].objective);
    for (const glm::dvec2 p : m.points) {
        Status s;
        s.at = p;
        d.update(s, 0.1f);
    }
    CHECK_FALSE(d.run());
    CHECK(d.progress().passed(plan.island().seed(), m.id));
    CHECK(d.percent() > 1.0f);
    CHECK_FALSE(d.start(m.id));  // passed: not again
    CHECK(d.outcome().id == m.id);
    CHECK(d.outcome().state == State::Passed);

    // A timed run left standing fails on time; quitting fails too; neither counts as passed.
    const Mission* timed = nullptr;
    for (const Mission& x : d.missions())
        if (x.kind == Kind::Checkpoints && x.time > 0.0f && x.id != m.id) timed = &x;
    REQUIRE(timed);
    REQUIRE(d.start(timed->id));
    Status s;
    s.at = timed->start;
    for (float t = 0.0f; t < timed->time + 1.0f && d.run(); t += 0.5f) d.update(s, 0.5f);
    CHECK_FALSE(d.run());
    CHECK(d.outcome().state == State::Failed);
    CHECK(d.outcome().fail == Fail::Time);
    d.update(s, 3.0f);
    CHECK(d.outcome().age == doctest::Approx(3.0f));
    REQUIRE(d.start(timed->id));  // failed runs can be tried again
    d.quit();
    CHECK_FALSE(d.run());
    CHECK(d.outcome().fail == Fail::Quit);
    CHECK_FALSE(d.progress().passed(plan.island().seed(), timed->id));

    // Fares: only in a taxi, the next open one in order, its beacon and arrowed blip.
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
    REQUIRE(d.start(fare));
    Status in = at(f.start);
    in.taxi = true;
    d.update(in, 0.1f);  // picked up where they wait
    REQUIRE(d.run());
    CHECK(d.run()->carrying());
    in.at = f.points[1];
    d.update(in, 0.1f);
    CHECK(d.outcome().state == State::Passed);
    CHECK(d.nextFare() == fare + 1);
    std::filesystem::remove(file);
}

#include "missions/givers.hpp"

TEST_CASE("missions: givers stand at the open starts near the player, in their series' look") {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "town_givers_test.txt";
    std::filesystem::remove(file);
    const town::Plan plan(42);
    const People people(42);
    Director d(plan, file);
    Givers g(people);
    const Mission& m = d.missions()[0];
    g.update(d, plan, m.start + m.facing * 5.0, 0.0f, false, 0.1f);
    REQUIRE(g.count() >= 1);
    CHECK(g.near(m.start + m.facing * 5.0, 8.0) == m.id);
    CHECK(g.near(m.start + m.facing * 50.0, 8.0) == -1);
    glm::dvec3 feet;
    float yaw = 0.0f;
    REQUIRE(g.where(m.id, feet, yaw));
    CHECK(feet.y > plan.island().ground(m.start));  // on the sidewalk
    CHECK(std::sin(yaw) == doctest::Approx(m.facing.x).epsilon(0.01));  // facing the road
    std::vector<int> variants;
    std::vector<glm::dvec3> at;
    std::vector<glm::mat4> joints;
    g.draws(variants, at, joints);
    CHECK(variants.size() == g.count());
    CHECK(joints.size() == g.count() * std::size_t(people.joints()));
    CHECK(std::find(variants.begin(), variants.end(), People::giver(0)) != variants.end());
    // Standing by the giver starts a talk: the jaw moves, the camera frames them from the front.
    CHECK(g.talking() == -1);
    float jaw = 0.0f;
    for (int i = 0; i < 40; ++i) {
        g.update(d, plan, m.start + m.facing * 2.0, 0.0f, false, 0.05f);
        jaw = std::max(jaw, g.jaw());
    }
    CHECK(g.talking() == m.id);
    CHECK(jaw > 0.3f);
    std::uint64_t seed = 0;
    float pitch = 0.0f;
    CHECK(g.voice(seed, pitch));
    CHECK(pitch > 90.0f);
    glm::dvec3 eye, target;
    REQUIRE(g.shot(eye, target));
    CHECK(glm::dot(glm::dvec2(eye.x, eye.z) - m.start, m.facing) > 1.5);
    CHECK(eye.y > feet.y + 1.2);
    g.update(d, plan, m.start + m.facing * 20.0, 8.0f, true, 0.05f);  // driving off declines
    CHECK(g.talking() == -1);
    // In a car, stopping a little further off is enough; moving slowly past is not.
    for (int i = 0; i < 20; ++i) g.update(d, plan, m.start + m.facing * 6.0, 3.0f, true, 0.05f);
    CHECK(g.talking() == -1);
    for (int i = 0; i < 20; ++i) g.update(d, plan, m.start + m.facing * 6.0, 0.2f, true, 0.05f);
    CHECK(g.talking() == m.id);
    // A run under way sends them home; far away there are none.
    REQUIRE(d.start(m.id));
    g.update(d, plan, m.start, 0.0f, false, 0.1f);
    CHECK(g.talking() == -1);
    CHECK(g.count() == 0);
    std::filesystem::remove(file);
}

TEST_CASE("missions: the next fare waits at its start for a taxi, and does not talk") {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "town_fares_test.txt";
    std::filesystem::remove(file);
    const town::Plan plan(42);
    const People people(plan.seed());
    Director d(plan, file);
    Givers g(people);
    const Mission& f = d.missions()[std::size_t(d.nextFare())];
    g.update(d, plan, f.start, 0.0f, true, 0.1f);
    CHECK(g.near(f.start, 1.0) == -1);  // not without a taxi
    for (int i = 0; i < 20; ++i) g.update(d, plan, f.start + f.facing * 4.0, 0.0f, true, 0.05f, true);
    CHECK(g.near(f.start, 1.0) == f.id);
    CHECK(g.talking() == -1);
    std::filesystem::remove(file);
}
