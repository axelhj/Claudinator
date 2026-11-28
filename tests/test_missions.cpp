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
    CHECK(r.carrying());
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
