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
