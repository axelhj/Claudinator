#include "traffic/lane_sampling.hpp"
#include "traffic/traffic.hpp"
#include "spawn_view.hpp"
#include <doctest.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <algorithm>

namespace {
traffic::Lane longLane(double z) {
    traffic::Lane lane;
    lane.pts = {{-100000, z}, {100000, z}};
    lane.speed = 24;
    traffic::measure(lane);
    return lane;
}
std::shared_ptr<traffic::Lanes> graph() {
    auto lanes = std::make_shared<traffic::Lanes>();
    lanes->lanes.push_back(longLane(0));
    lanes->lanes[0].node = 0;
    lanes->nodes.push_back({{100000, 0}, 1, 0});
    for (const auto cell : traffic::laneCells(lanes->lanes[0]))
        lanes->byCell[grid::key(cell)].push_back(0);
    lanes->cars[grid::key({0, 0})] = 6;
    return lanes;
}
void road(phys::World &world) {
    gen::CellColliders floor;
    floor.cell = {0, 0};
    floor.triangles = {{-512, 0, -512}, {-512, 0, 512}, {512, 0, -512},
                       {512, 0, -512},  {-512, 0, 512}, {512, 0, 512}};
    world.addStatic(floor);
}
} // namespace
TEST_CASE("traffic long lanes index middle cells and sample local arcs") {
    const auto lane = longLane(0);
    const auto cells = traffic::laneCells(lane);
    for (int x : {-200, -1, 0, 200})
        CHECK(std::find(cells.begin(), cells.end(), grid::CellCoord{x, 0}) != cells.end());
    for (int i = 0; i < 100; ++i) {
        const auto arc = traffic::localLaneArc(lane, {-128, -10}, {128, 10}, float(i) / 99);
        REQUIRE(arc);
        const auto p = lane.point(*arc);
        CHECK(p.x >= -128.00001);
        CHECK(p.x <= 128.00001);
        CHECK(p.y == 0);
    }
    CHECK_FALSE(traffic::localLaneArc(lane, {-128, 10}, {128, 20}, .5f));
    traffic::Lane diagonal;
    diagonal.pts = {{-512, -512}, {512, 512}};
    traffic::measure(diagonal);
    const auto diagonalCells = traffic::laneCells(diagonal);
    for (int x = -2; x <= 2; ++x)
        CHECK(std::find(diagonalCells.begin(), diagonalCells.end(), grid::CellCoord{x, x}) != diagonalCells.end());
}
TEST_CASE("traffic on sparse highways spawns locally with spacing and loaded coverage") {
    phys::World world;
    road(world);
    traffic::Traffic flow(world, 42);
    flow.setLanes(graph());
    const auto loaded = [](glm::dvec2 p) { return glm::length(p) < 210; };
    for (int i = 0; i < 200; ++i)
        flow.update({0, 0, 0}, loaded, {}, 0);
    CHECK(flow.count() == 6);
    std::vector<traffic::Obstacle> cars;
    flow.obstacles(cars);
    for (std::size_t i = 0; i < cars.size(); ++i) {
        CHECK(glm::length(cars[i].pos) >= traffic::Traffic::kSpawnNear);
        CHECK(glm::length(cars[i].pos) <= traffic::Traffic::kSpawnFar);
        for (std::size_t j = 0; j < i; ++j)
            CHECK(glm::distance(cars[i].pos, cars[j].pos) > 15);
    }
}
TEST_CASE("driving permits distant visible traffic but on-foot view guard remains") {
    const auto count = [](bool driving, SpawnView::Mode mode = SpawnView::Mode::Gameplay) {
        phys::World world;
        road(world);
        traffic::Traffic flow(world, 42);
        flow.setLanes(graph());
        Camera camera;
        camera.pos = {0, 2, 0};
        camera.yaw = 1.57079632679f;
        SpawnView view(camera, 16.0f / 9.0f, mode);
        const auto loaded = [](glm::dvec2 p) { return p.x > 0 && glm::length(p) < 210; };
        for (int i = 0; i < 200; ++i)
            flow.populate({0, 0, 0}, loaded, {}, view, 1, driving);
        std::vector<traffic::Obstacle> cars;
        flow.obstacles(cars);
        for (const auto &car : cars)
            if (mode == SpawnView::Mode::Gameplay) CHECK(car.pos.x >= 170);
        return flow.count();
    };
    CHECK(count(false) == 0);
    CHECK(count(true) > 0);
    CHECK(count(false, SpawnView::Mode::Arrival) > 0);
    CHECK(count(false, SpawnView::Mode::DebugFlight) > 0);
}

TEST_CASE("driving near traffic requires complete opaque concealment") {
    const auto count = [](float wallHeight, float halfWidth) {
        phys::World world;
        road(world);
        JPH::BodyCreationSettings wall(new JPH::BoxShape({.5f, wallHeight * .5f, halfWidth}),
                                       {40, wallHeight * .5f, 0}, JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                       phys::layers::kStatic);
        world.bodies().CreateAndAddBody(wall, JPH::EActivation::DontActivate);
        traffic::Traffic flow(world, 42);
        flow.setLanes(graph());
        Camera camera;
        camera.pos = {0, 2, 0};
        camera.yaw = 1.57079632679f;
        SpawnView view(camera, 16.0f / 9.0f);
        const auto loaded = [](glm::dvec2 p) { return p.x > 70 && p.x < 150; };
        for (int i = 0; i < 200; ++i)
            flow.populate({0, 0, 0}, loaded, {}, view, 1, true);
        return flow.count();
    };
    CHECK(count(2, 20) == 0);
    CHECK(count(6, .5f) == 0);
    CHECK(count(6, 20) > 0);
}
