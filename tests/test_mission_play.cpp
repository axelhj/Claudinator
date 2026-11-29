// Missions in play: the givers and their talks, fares waiting for a taxi, the trophy.
#include "missions/cup.hpp"
#include "missions/director.hpp"
#include "missions/givers.hpp"
#include "plan.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <algorithm>
#include <filesystem>

using namespace missions;

namespace {

Status statusAt(glm::dvec2 p, bool taxi = false) {
    Status s;
    s.at = p;
    s.taxi = taxi;
    return s;
}

}  // namespace

TEST_CASE("missions: givers stand at the offered starts near the player, in their series' look") {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "town_givers_test.txt";
    std::filesystem::remove(file);
    const town::Plan& plan = plan42();
    const People people(42);
    Director d(plan, file);
    Givers g(people);
    const Mission& m = d.missions()[0];
    g.update(d, plan, m.start + m.facing * 5.0, 0.0f, false, 0.1f);
    REQUIRE(g.count() >= 1);
    CHECK(g.count() <= 4);  // one offered mission per series at most
    CHECK(g.near(m.start + m.facing * 5.0, 8.0) == m.id);
    CHECK(g.near(d.missions()[1].start, 8.0) == -1);  // the second is not on offer yet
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
    CHECK(variants.empty());  // unseen till their talk
    // Standing by the giver starts a talk: the jaw moves, the camera frames them from the front.
    CHECK(g.talking() == -1);
    float jaw = 0.0f;
    for (int i = 0; i < 40; ++i) {
        g.update(d, plan, m.start + m.facing * 2.0, 0.0f, false, 0.05f);
        jaw = std::max(jaw, g.jaw());
    }
    CHECK(g.talking() == m.id);
    CHECK(jaw > 0.3f);
    g.draws(variants, at, joints);  // the talker shows
    CHECK(variants.size() == 1);
    CHECK(joints.size() == std::size_t(people.joints()));
    CHECK(variants[0] == People::giver(0));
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
    const town::Plan& plan = plan42();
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


TEST_CASE("missions: the trophy cup's profile rises from its plinth to a wide rim") {
    const std::vector<glm::vec2> p = cupProfile();
    REQUIRE(p.size() > 10);
    CHECK(p.front().y == 0.0f);
    CHECK(p.back().y == 1.0f);
    float widest = 0.0f;
    for (std::size_t i = 0; i < p.size(); ++i) {
        CHECK(p[i].x > 0.0f);
        if (i) CHECK(p[i].y >= p[i - 1].y);
        widest = std::max(widest, p[i].x);
    }
    CHECK(p.back().x == widest);  // the rim is the widest
}

TEST_CASE("missions: passing all 75 awards the trophy once, kept in the progress file") {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "town_trophy_test.txt";
    std::filesystem::remove(file);
    const town::Plan& plan = plan42();
    {
        Director d(plan, file);
        for (const Mission& m : d.missions()) {
            CHECK(d.trophyAge() < 0.0f);
            REQUIRE(d.start(m.id));
            for (const glm::dvec2 p : m.points) {
                Status s = statusAt(p, true);
                s.driving = true;
                d.update(s, 0.1f);
            }
            REQUIRE(d.outcome().state == State::Passed);
        }
        CHECK(d.percent() == doctest::Approx(100.0f));
        CHECK(d.trophyAge() == 0.0f);
        d.update(statusAt({0, 0}), 0.5f);
        CHECK(d.trophyAge() == doctest::Approx(0.5f));
    }
    const Director again(plan, file);  // a new game of the same seed: the trophy kept, no award screen
    CHECK(again.progress().trophy(plan.island().seed()));
    CHECK(again.trophyAge() < 0.0f);
    std::filesystem::remove(file);
}
