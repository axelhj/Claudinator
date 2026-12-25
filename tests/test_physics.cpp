#include "gen/cell.hpp"
#include "gen/colliders.hpp"
#include "gen/road_mesh.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/signs.hpp"
#include "physics.hpp"
#include "shared_plan.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

#include <doctest.h>

#include <cmath>

namespace {

                                                                                       
gen::CellColliders floor(std::vector<gen::ColliderBox> boxes = {}) {
    gen::CellColliders c;
    c.triangles = {{0, 0, 0}, {0, 0, 20}, {20, 0, 0}, {20, 0, 0}, {0, 0, 20}, {20, 0, 20}};
    c.boxes = std::move(boxes);
    return c;
}

}              

TEST_CASE("a sign post stops a cast at bumper height") {
    const auto& plan = plan42();
    const grid::CellCoord cell{0, 0};
    const auto spots = gen::signSpots(plan, cell);
    REQUIRE_FALSE(spots.empty());
    const auto& sign = spots.front();
    const auto shapes = gen::cellColliders(plan, cell);
    gen::CellColliders fixture;
    fixture.cell = cell;
    const auto local = sign.pos - grid::cellOrigin(cell);
    for (const auto& box : shapes.boxes)
        if (box.centre.x == float(local.x) && box.centre.z == float(local.y) &&
            box.half.x == gen::kSignPostHalfWidth) fixture.boxes.push_back(box);
    REQUIRE(fixture.boxes.size() == 1);
    phys::World world;
    world.addStatic(fixture);
    world.step();
    CHECK(world.sphereCast({sign.pos.x - 3.0, sign.base + 0.5, sign.pos.y},
                          {1, 0, 0}, 6.0f, 0.20f) == doctest::Approx(2.77).epsilon(0.01));
}

TEST_CASE("physics: a ball dropped on the floor comes to rest on it") {
    phys::World world;
    world.addStatic(floor());
    JPH::BodyInterface& bi = world.bodies();
    JPH::BodyCreationSettings s(new JPH::SphereShape(0.5f), JPH::RVec3(10, 3, 10),
                                JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic,
                                phys::layers::kMoving);
    const JPH::BodyID ball = bi.CreateAndAddBody(s, JPH::EActivation::Activate);
    for (int i = 0; i < 180; ++i) world.step();
    CHECK(bi.GetPosition(ball).GetY() == doctest::Approx(0.5f).epsilon(0.02));
}

TEST_CASE("physics: fixed steps and the sphere cast") {
    phys::World world;
    CHECK(world.due(phys::World::kStep * 2.5f) == 2);
    CHECK(world.alpha() == doctest::Approx(0.5f).epsilon(0.01));
    CHECK(world.due(10.0f) == phys::World::kMaxSteps);                            

    gen::ColliderBox wall;                                 
    wall.centre = {15, 2, 10};
    wall.half = {1, 2, 5};
    world.addStatic(floor({wall}));
    world.step();                                    
    CHECK(world.sphereCast({5, 1, 10}, {1, 0, 0}, 20.0f, 0.5f) == doctest::Approx(8.5f).epsilon(0.01));
    CHECK(world.sphereCast({5, 6, 10}, {1, 0, 0}, 20.0f, 0.5f) == doctest::Approx(20.0f));
    CHECK(world.groundBelow(3, 3, 10, -10) == doctest::Approx(0.0f).epsilon(0.01));
    CHECK(world.groundBelow(15, 10, 10, -10) == doctest::Approx(4.0f).epsilon(0.01));
    CHECK(world.groundBelow(-5, 3, 10, -10) == doctest::Approx(-10.0f));
}

TEST_CASE("cell colliders: ground triangles and one box round each building first") {
    const town::Plan& plan = plan42();
    const grid::CellCoord cell{-1, -1};                                
    const gen::CellColliders c = gen::cellColliders(plan, cell);
    REQUIRE(c.triangles.size() % 3 == 0);
    CHECK(c.triangles.size() > 3 * 2048);                                       
    std::vector<Vertex> terrain, roads;
    gen::addTerrain(terrain, plan.island(), cell, 0);
    gen::addRoads(roads, plan, cell, 0);
    std::vector<glm::vec3> roadSurface;
    for (const auto& v : roads)
        if (v.material != std::uint32_t(Material::TrimPaint)) roadSurface.push_back(v.pos);
    CHECK(roadSurface.size() < roads.size());
    REQUIRE(c.triangles.size() >= terrain.size() + roadSurface.size());
    CHECK(std::equal(roadSurface.begin(), roadSurface.end(), c.triangles.begin() + terrain.size()));
    const std::vector<gen::Placement> placements = gen::planCell(plan, cell);
    REQUIRE(c.boxes.size() >= placements.size());                           
    for (std::size_t i = 0; i < placements.size(); ++i) {
        const gen::ColliderBox& b = c.boxes[i];
        CHECK(b.half.x > 0.5f);                                           
        CHECK(b.half.z > 0.5f);
        CHECK(b.centre.y - b.half.y == doctest::Approx(placements[i].footing));
        CHECK(b.centre.y + b.half.y > placements[i].base + 3.0f);
        CHECK(glm::length(glm::vec2(b.centre.x, b.centre.z) - placements[i].centre) <
              glm::length(placements[i].lot.size()));
    }
}
