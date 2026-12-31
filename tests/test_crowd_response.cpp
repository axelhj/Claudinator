#include "crowd/car_response.hpp"
#include "crowd/crowd.hpp"
#include "gen/car.hpp"
#include "fences.hpp"
#include <doctest.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

namespace {
crowd::CarTarget target() {
    return {7, gen::Model::Sedan, glm::mat4(1), {0, 0, 0}};
}
traffic::Lanes walk() {
    traffic::Lanes graph;
    traffic::Lane lane;
    lane.pts = {{0, 0}, {30, 0}};
    lane.next = {0};
    lane.halfWidth = 2;
    traffic::measure(lane);
    graph.lanes.push_back(lane);
    graph.byCell[grid::key({0, 0})] = {0};
    return graph;
}
}
TEST_CASE("hostile door arrival has hysteresis and punch cooldown") {
    auto car = target();
    crowd::CarResponse response;
    const auto at = car.door();
    response.update(&car, at + glm::vec3(.6f, 0, 0), .1f, false);
    REQUIRE(response.arrived());
    CHECK(response.punch());
    for (int i = 0; i < 6; ++i) {
        response.update(&car, at + glm::vec3(i % 2 ? .8f : .6f, 0, 0), .1f, false);
        CHECK(response.arrived());
        CHECK_FALSE(response.punch());
    }
    response.update(&car, at + glm::vec3(2, 0, 0), .1f, false);
    CHECK_FALSE(response.arrived());
}
TEST_CASE("hostile slow-car assault opens the door and ejects exactly once") {
    auto car = target();
    crowd::CarResponse response;
    int exits = 0;
    bool open = false, pulling = false;
    for (int i = 0; i < 300; ++i) {
        response.update(&car, car.door(), .02f, true);
        if (response.sequence()) {
            open |= response.sequence()->door() > .5f;
            pulling |= response.sequence()->driver().has_value();
        }
        exits += response.exit().has_value();
    }
    CHECK(open);
    CHECK(pulling);
    CHECK(exits == 1);
}
TEST_CASE("hostile assault cancels on acceleration removal or lost reach") {
    auto car = target();
    crowd::CarResponse response;
    response.update(&car, car.door(), 1, true);
    REQUIRE(response.sequence());
    SUBCASE("car accelerates") {
        car.velocity = {2, 0, 0};
        response.update(&car, car.door(), 1, true);
    }
    SUBCASE("attacker or car removed") {
        response.update(nullptr, car.door(), 1, true);
    }
    SUBCASE("attacker knocked away") {
        response.update(&car, car.door() + glm::vec3(3, 0, 0), 1, true);
    }
    CHECK_FALSE(response.sequence());
    CHECK_FALSE(response.exit());
    CHECK_FALSE(response.arrived());
}
TEST_CASE("car impact keeps the contact position and wins over pursuit") {
    const auto graph = walk();
    crowd::Walker walker(graph, 0, 5, 42);
    const auto at = walker.pos();
    std::vector<traffic::Obstacle> cars{{at, {0, 1}, {0, 45}, 2, 1, 0}};
    crowd::Threats threats;
    threats.cars = &cars;
    threats.pursuit = at + glm::vec2(20, 0);
    walker.update(threats, .1f);
    CHECK(walker.state() == crowd::WalkerState::Down);
    CHECK(walker.knockedThisFrame());
    CHECK(walker.pos() == at);
}
TEST_CASE("crowd creates the car-impact ragdoll at contact in the same update") {
    static const People variants(42);
    phys::World world;
    JPH::BodyCreationSettings floor(new JPH::BoxShape(JPH::Vec3(50, 1, 50)), JPH::RVec3(0, -1, 0),
                                    JPH::Quat::sIdentity(), JPH::EMotionType::Static, phys::layers::kStatic);
    world.bodies().CreateAndAddBody(floor, JPH::EActivation::DontActivate);
    crowd::Crowd people(variants, world, 42);
    people.setWalks(std::make_shared<traffic::Lanes>(walk()));
    people.stepOut({5, 0, 1}, 0, 1);
    REQUIRE(people.count() == 1);
    const auto at = people.walker(0).pos();
    const auto witness=people.witness({at.x,0,at.y},10.);
    REQUIRE(witness!=0);
    bool player=false;
    SUBCASE("a civilian is driving") {}
    SUBCASE("the player is driving") { player=true; }
    int events=0;
    people.onInjury([&](auto id,auto where,bool attributed) {
        ++events;
        CHECK(id==witness);
        CHECK(glm::distance(glm::vec2(where.x,where.z),at)<.01f);
        CHECK(attributed==player);
    });
    std::vector<traffic::Obstacle> cars{{at, {0, 1}, {0, 45}, 2, 1, 0, player}};
    people.update({50, 0, 50}, {}, {}, [](glm::dvec2) { return true; }, cars, .1f, true);
    CHECK(people.ragdolls() == 1);
    CHECK(people.walker(0).pos() == at);
    CHECK(people.witness({at.x,0,at.y},10.)==0);
    CHECK(events==1);
    std::vector<int> looks;
    std::vector<glm::dvec3> feet;
    std::vector<glm::mat4> joints;
    people.draws(looks, feet, joints);
    REQUIRE(feet.size() == 1);
    const double height = feet.front().y;
    world.step();
    world.step();
    looks.clear();
    feet.clear();
    joints.clear();
    people.draws(looks, feet, joints);
    CHECK(feet.front().y - height < .15);
}

TEST_CASE("hostile crowd approaches a car door steadily and impact cancels its assault") {
    static const People variants(42);
    phys::World world;
    JPH::BodyCreationSettings floor(new JPH::BoxShape(JPH::Vec3(50, 1, 50)), JPH::RVec3(0, -1, 0),
                                    JPH::Quat::sIdentity(), JPH::EMotionType::Static, phys::layers::kStatic);
    world.bodies().CreateAndAddBody(floor, JPH::EActivation::DontActivate);
    std::uint64_t seed = 0;
    while (rng::hash(seed, std::uint64_t(1), 0xA60) % 100 >= 24)
        ++seed;
    crowd::Crowd people(variants, world, seed);
    people.setWalks(std::make_shared<traffic::Lanes>(walk()));
    auto car = target();
    car.body = glm::translate(glm::mat4(1), {8, .25f, 8}) * glm::rotate(glm::mat4(1), .4f, glm::vec3(0, 1, 0));
    const auto outward = glm::vec3(car.body[0]);
    auto start = car.door() + outward * 2.0f;
    SUBCASE("driver side") {}
    SUBCASE("already at the door against the body") {
        start = car.door() - .18f * outward;
    }
    SUBCASE("passenger side") { start -= outward * 7.0f; }
    SUBCASE("behind the trunk") { start = glm::vec3(car.body[3]) - glm::vec3(car.body[2]) * 5.0f; }
    start.y = 0;
    people.stepOut(start, 0, 1);
    REQUIRE(people.count() == 1);
    const auto focus = glm::vec3(car.body[3]);
    people.provoke(focus);
    REQUIRE(people.hostiles() == 1);
    const auto half = gen::carHalfExtents(car.model);
    const auto forward = glm::vec3(car.body[2]);
    std::vector<traffic::Obstacle> cars{{{focus.x, focus.z}, {forward.x, forward.z}, {}, half.z, half.x, 0}};
    const auto update = [&] {
        people.update(focus, {}, {}, [](glm::dvec2) { return true; }, cars, 1.0f / 60.0f, true, nullptr, &car);
        world.step();
    };
    int exits = 0, stationaryFrames = 0;
    bool opened = false, pulling = false;
    std::optional<glm::vec2> stopped;
    float jitter = 0, speed = 0;
    for (int i = 0; i < 300; ++i) {
        const auto previous = people.walker(0).pos();
        update();
        REQUIRE(glm::distance(previous, people.walker(0).pos()) < .09f);
        if (const auto &interaction = people.carInteraction()) {
            opened = opened || interaction->door > .5f;
            pulling = pulling || interaction->driver.has_value();
            exits += interaction->exit.has_value();
            if (opened && !stopped) stopped = people.walker(0).pos();
        }
        if (stopped) {
            ++stationaryFrames;
            jitter = std::max(jitter, glm::distance(*stopped, people.walker(0).pos()));
            speed = std::max(speed, glm::length(people.walker(0).velocity()));
        }
    }
    CHECK(opened);
    CHECK(pulling);
    CHECK(exits == 1);
    CHECK(stationaryFrames > 120);
    CHECK(jitter < .05f);
    CHECK(speed < .05f);
    CHECK(glm::distance(people.walker(0).pos(), glm::vec2(car.door().x, car.door().z)) < 1.0f);
    ++car.id;
    for (int i = 0; i < 120 && (!people.carInteraction() || !people.carInteraction()->driver); ++i)
        update();
    REQUIRE(people.carInteraction());
    REQUIRE(people.carInteraction()->driver);
    const auto contact = people.walker(0).pos();
    cars.front().pos = contact;
    cars.front().vel = glm::vec2(forward.x, forward.z) * 10.0f;
    car.velocity = forward * 10.0f;
    people.update(focus, {}, {}, [](glm::dvec2) { return true; }, cars, 1.0f / 60.0f, true, nullptr, &car);
    CHECK(people.ragdolls() == 1);
    CHECK(people.walker(0).pos() == contact);
    CHECK_FALSE(people.carInteraction());
}

TEST_CASE("walker takes a narrow gap without advancing along the path through a barrier") {
    const auto graph = walk();
    crowd::Walker walker(graph, 0, 4., 42);
    crowd::Threats threats;
    threats.blocked = [](glm::vec2 p) {
        return p.x >= 8.f && p.x <= 11.f && p.y >= -.72f;
    };
    float minSide = 0.f, longestStep = 0.f;
    for (int i = 0; i < 390; ++i) {
        const auto before = walker.pos();
        walker.update(threats, 1.f / 30.f);
        REQUIRE_FALSE(threats.blocked(walker.pos()));
        minSide = std::min(minSide, walker.pos().y);
        longestStep = std::max(longestStep, glm::distance(before, walker.pos()));
    }
    CHECK(minSide < -.72f);
    CHECK(walker.pos().x > 12.f);
    CHECK(walker.pos().y > 0.f);
    CHECK(longestStep < .11f);
}

TEST_CASE("walker turns onto the reverse walkway when a wall blocks both sides") {
    auto graph = walk();
    auto reverse = graph.lanes.front();
    std::reverse(reverse.pts.begin(), reverse.pts.end());
    traffic::measure(reverse);
    graph.lanes.push_back(reverse);
    graph.byCell[grid::key({0, 0})].push_back(1);
    crowd::Walker walker(graph, 0, 4., 42);
    crowd::Threats threats;
    threats.blocked = [](glm::vec2 p) { return p.x >= 8.f; };
    for (int i = 0; i < 180; ++i) {
        walker.update(threats, 1.f / 30.f);
        REQUIRE(walker.pos().x < 8.f);
    }
    CHECK(walker.lane() == 1);
    CHECK(walker.pos().x < 6.f);
    CHECK(walker.velocity().x < -1.f);
}

TEST_CASE("crowd steps onto a kerb, walks around solid obstacles and stays on the ground") {
    static const People variants(42);
    phys::World world;
    const auto box = [&](JPH::RVec3 at, JPH::Vec3 half) {
        JPH::BodyCreationSettings body(new JPH::BoxShape(half), at, JPH::Quat::sIdentity(),
                                       JPH::EMotionType::Static, phys::layers::kStatic);
        world.bodies().CreateAndAddBody(body, JPH::EActivation::DontActivate);
    };
    box({0, -1, 0}, {50, 1, 50});
    box({5.9, .08, 0}, {.48f, .08f, 3});
    phys::Fences fences(world);
    SUBCASE("a breakable fence blocks walkers while still standing") {
        fences.add({0,0}, {{{8,0,-.45f},{8,0,2.65f},1.f,.06f,false,0x101,glm::vec3(.9f)}});
    }
    SUBCASE("a low wall cannot become the new floor") {
        box({8, .36, 1.1}, {.14f, .36f, 1.55f});
    }
    SUBCASE("a raised rail cannot be passed through") {
        box({8, 1.25, 1.1}, {.08f, .08f, 1.55f});
    }
    SUBCASE("a tall wall cannot be missed by starting a ground ray inside it") {
        box({8, 3., 1.1}, {.08f, 3.f, 1.55f});
    }
    crowd::Crowd people(variants, world, 42);
    people.setWalks(std::make_shared<traffic::Lanes>(walk()));
    people.stepOut({4, 0, 0}, 0, 1);
    std::vector<traffic::Obstacle> positions;
    float highest = 0.f;
    bool passed = false;
    for (int i = 0; i < 720; ++i) {
        people.update({35, 0, 35}, {}, {}, [](glm::dvec2) { return true; }, {}, phys::World::kStep, true);
        positions.clear();
        people.obstacles(positions);
        REQUIRE(positions.size() == 1);
        const auto p = positions.front();
        highest = std::max(highest, p.y);
        if (std::abs(p.pos.x - 8.f) < .07f) {
            REQUIRE(p.pos.y < -.68f);
            passed = true;
        }
    }
    CHECK(passed);
    CHECK(highest == doctest::Approx(.16f));
    CHECK(people.walker(0).pos().x > 11.f);
}

TEST_CASE("crowd turns back at an unsupported drop instead of walking on air") {
    static const People variants(42);
    phys::World world;
    JPH::BodyCreationSettings floor(new JPH::BoxShape(JPH::Vec3(8, 1, 50)), JPH::RVec3(0, -1, 0),
                                    JPH::Quat::sIdentity(), JPH::EMotionType::Static, phys::layers::kStatic);
    world.bodies().CreateAndAddBody(floor, JPH::EActivation::DontActivate);
    crowd::Crowd people(variants, world, 42);
    people.setWalks(std::make_shared<traffic::Lanes>(walk()));
    people.stepOut({4, 0, 0}, 0, 1);
    float furthest = 0.f;
    for (int i = 0; i < 420; ++i) {
        people.update({35, 0, 35}, {}, {}, [](glm::dvec2) { return true; }, {}, phys::World::kStep, true);
        furthest = std::max(furthest, people.walker(0).pos().x);
    }
    CHECK(furthest > 7.8f);
    CHECK(furthest <= 8.01f);
    CHECK(people.walker(0).pos().x < 6.f);
}
