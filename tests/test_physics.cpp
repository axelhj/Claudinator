#include "cars.hpp"
#include "gen/cell.hpp"
#include "gen/colliders.hpp"
#include "gen/road_mesh.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/signs.hpp"
#include "physics.hpp"
#include "road_mesh_samples.hpp"
#include "traffic/driver.hpp"
#include "vehicle_test.hpp"
#include "window_jump.hpp"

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

TEST_CASE("cell colliders: ground triangles and the primary box of each building first") {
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
        if (placements[i].fuel && !placements[i].services) {
            // The walk-in kiosk's primary collider is its solid back
            // wall. Extending it across the shop would block the counter.
            CHECK(b.half.x == doctest::Approx(4.3f));
            CHECK(b.half.z == doctest::Approx(.1f));
            CHECK(b.centre.y+b.half.y == doctest::Approx(placements[i].base+3.83f));
        } else CHECK(b.half.z > 0.5f);
        CHECK(b.centre.y - b.half.y == doctest::Approx(placements[i].footing));
        if (placements[i].dealership()) {
            CHECK(b.centre.y + b.half.y == doctest::Approx(placements[i].base));
            CHECK(std::count_if(c.extras.begin(),c.extras.end(),[&](const auto& pair){ return pair.first==i; })==8);
        } else CHECK(b.centre.y + b.half.y > placements[i].base + 3.0f);
        CHECK(glm::length(glm::vec2(b.centre.x, b.centre.z) - placements[i].centre) <
              glm::length(placements[i].lot.size()));
    }
}


TEST_CASE("vehicle: crosses the graded seed 42 mountain junction in both directions") {
    const town::Plan& plan = plan42();
    const glm::dvec2 node(-25660.2, 6743.67);
    const auto cell = grid::cellAt(node.x, node.y);
    road_mesh_test::RoadMeshes mesh;
    phys::World world;
    for (int x = cell.x - 1; x <= cell.x + 1; ++x)
        for (int z = cell.z - 1; z <= cell.z + 1; ++z)
            world.addStatic(gen::cellColliders(plan, {x, z}));
    const glm::dvec2 branch = glm::normalize(glm::dvec2(24.6, -35.54));
    const glm::dvec2 highway = glm::normalize(glm::dvec2(6.7, 0.33));
    for (const glm::dvec2 axis : {branch, highway}) {
        for (const double sign : {-1.0, 1.0}) {
            const glm::dvec2 forward = axis * sign;
            // This crossing now has a raised deck. Drive the right lane on
            // the highway instead of spawning on its concrete median.
            const auto right=glm::dvec2(-forward.y,forward.x);
            const glm::dvec2 start = node - forward * 34.0 + right*(axis==highway ? town::kHighwayLanes[1] : 0.);
            const float ground = world.groundBelow(start.x, start.y, 100.0f, 20.0f);
            REQUIRE(ground > 20.0f);
            for (const float speed : {10.0f, 35.0f}) {
                CAPTURE(axis.x);
                CAPTURE(sign);
                CAPTURE(speed);
                phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan),
                                  {float(start.x), ground + 0.10f, float(start.y)},
                                  float(std::atan2(forward.x, forward.y)));
                vehicle_test::run(world, car, {}, 0.75f);
                REQUIRE(car.wheelsOnGround() == 4);
                world.bodies().SetLinearVelocity(car.id(), JPH::Vec3(float(forward.x) * speed, 0.0f, float(forward.y) * speed));
                double progress = -34.0;
                double minimumAt = 0.0;
                int contacts = 4;
                float slowest = speed;
                for (int step = 0; step < 420 && progress < 16.0; ++step) {
                    car.drive({}, phys::World::kStep);
                    world.step();
                    car.afterStep();
                    const glm::vec3 p = car.position();
                    progress = glm::dot(glm::dvec2(p.x, p.z) - node, forward);
                    if (progress >= -16.0 && progress <= 16.0) {
                        if (car.wheelsOnGround() < contacts) {
                            contacts = car.wheelsOnGround();
                            minimumAt = progress;
                        }
                        slowest = std::min(slowest, car.forwardSpeed());
                    }
                }
                CAPTURE(minimumAt);
                CHECK(progress >= 16.0);
                CHECK(contacts >= 2);
                CHECK(slowest > speed * 0.72f);
            }
        }
    }

    for (const double offset : {-4.25, 4.25}) {
        const glm::dvec2 across(-branch.y, branch.x);
        float highestIntrusion = 0.0f;
        for (double s = -28.0; s <= 28.0; s += 0.5) {
            const glm::dvec2 p = node + branch * s + across * offset;
            const float ceiling=float(town::roadHeight(plan.island(),p)+4.);
            REQUIRE(mesh.covered(p, Material::Asphalt,ceiling));
            highestIntrusion = std::max(highestIntrusion, world.groundBelow(p.x, p.y, ceiling, 20.0f) - mesh.top);
        }
        CAPTURE(offset);
        CHECK(highestIntrusion < 0.02f);
    }

    const auto roads = plan.roadsNear(cell, 60.0);
    const auto graph = traffic::buildLanes(plan, &roads);
    for (const auto& n : graph.nodes) CHECK(glm::distance(n.pos,node)>.1);
}

TEST_CASE("vehicle: all twelve turns at a graded four-way crossing") {
    const auto& plan=plan42();
    const glm::dvec2 node(-5239.11, 22812.);
    const auto cell=grid::cellAt(node.x,node.y);
    const auto roads=plan.roadsNear(cell,60.);
    auto graph=traffic::buildLanes(plan,&roads);
    int junction = -1;
    for (std::size_t n=0;n<graph.nodes.size();++n)
        if (glm::distance(graph.nodes[n].pos,node)<.15) junction=int(n);
    REQUIRE(junction >= 0);
    REQUIRE(graph.nodes[std::size_t(junction)].degree == 4);
    road_mesh_test::RoadMeshes mesh;
    phys::World world;
    for (int x = cell.x-1; x <= cell.x+1; ++x)
        for (int z = cell.z-1; z <= cell.z+1; ++z)
            world.addStatic(gen::cellColliders(plan, {x, z}));
    int routes = 0;
    for (std::size_t id = 0; id < graph.lanes.size(); ++id) {
        auto& incoming = graph.lanes[id];
        if (incoming.link || incoming.node != junction) continue;
        const auto turns = incoming.next;
        REQUIRE(turns.size() == 3);
        for (const int turn : turns) {
            CAPTURE(id);
            CAPTURE(turn);
            ++routes;
            incoming.next = {turn};
            const auto& link = graph.lanes[std::size_t(turn)];
            REQUIRE(link.link);
            const int exit = link.next.front();
            for (double s = 0.0; s <= link.length(); s += 0.5) {
                const auto p = link.point(s);
                REQUIRE(mesh.covered(p, Material::Asphalt));
                CHECK(std::abs(world.groundBelow(p.x, p.y, 100.0f, 20.0f) - mesh.top) < 0.02f);
            }

            const double at = std::max(0.0, incoming.length() - 13.0);
            const glm::dvec2 p = incoming.point(at), d = incoming.dir(at);
            const float ground = world.groundBelow(p.x, p.y, 100.0f, 20.0f);
            phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan),
                              {float(p.x), ground + 0.1f, float(p.y)}, float(std::atan2(d.x, d.y)));
            vehicle_test::run(world, car, {}, 0.75f);
            traffic::Driver driver(graph, int(id), at, car.spec().wheelbase, 42);
            bool arrived = false;
            for (int step = 0; step < 600 && !arrived; ++step) {
                const glm::vec3 pos = car.position();
                const glm::mat4 body = car.body(1.0f);
                const traffic::Sense sense{{pos.x, pos.z}, {body[2].x, body[2].z}, car.forwardSpeed(), body[1].y > 0.7f};
                car.drive(driver.update(sense, phys::World::kStep), phys::World::kStep);
                world.step();
                car.afterStep();
                arrived = driver.lane() == exit && driver.along() >= 5.0;
            }
            CAPTURE(exit);
            CAPTURE(driver.along());
            CHECK(arrived);
        }
        incoming.next = turns;
    }
    CHECK(routes == 12);
}

TEST_CASE("vehicle interpolation stays smooth at the edge of the mainland") {
    phys::World world;
    auto fixture = floor();
    fixture.cell = {3100, -1800};
    world.addStatic(fixture);
    const auto origin = grid::cellOrigin(fixture.cell);
    const glm::dvec3 at(origin.x + 8.0, 0.1, origin.y + 8.0);
    phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan), at, 0.0f);
    vehicle_test::run(world, car, {}, 0.75f);
    REQUIRE(car.wheelsOnGround() == 4);
    world.bodies().SetLinearVelocity(car.id(), JPH::Vec3(0, 0, 1.0f));
    world.step();
    car.afterStep();
    const auto offset = glm::dvec3(origin.x, 0.0, origin.y);
    const auto first = glm::vec3(car.body(0.0f, offset)[3]);
    const auto middle = glm::vec3(car.body(0.5f, offset)[3]);
    const auto end = glm::vec3(car.body(1.0f, offset)[3]);
    CHECK(end.z - first.z > 0.01f);
    CHECK(middle.z > first.z);
    CHECK(end.z > middle.z);
    CHECK(middle.z == doctest::Approx((first.z + end.z) * 0.5f).epsilon(0.00001f));
}

TEST_CASE("graded mountain roads remain above the terrain and its collision surface") {
    road_mesh_test::RoadMeshes mesh;
    const auto& land = mesh.plan.island();
    glm::dvec2 worst{};
    double intrusion = 0.0;
    for (const auto& road : mesh.plan.roads().roads) {
        if (!road.grade) continue;
        double arc = 0.0;
        for (std::size_t n = 1; n < road.pts.size(); ++n) {
            const auto start = road.pts[n - 1], end = road.pts[n];
            const double len = glm::distance(start, end);
            if (len <= 1e-6) continue;
            const auto along = (end - start) / len;
            const glm::dvec2 sideways(-along.y, along.x);
            for (double t = 4.0; t < len - 2.0; t += 8.0) {
                for (const double sign : {-1.0, 1.0}) {
                    const auto p = start + along * t + sideways * (sign * (road.width * .5 - .7));
                    if (land.groundBeforeRoadCuts(p) - road.gradeAt(arc + t) <= intrusion) continue;
                    if (!mesh.covered(p, Material::Asphalt)) continue;
                    const double overlap = land.groundBeforeRoadCuts(p) - mesh.top;
                    if (overlap > intrusion) intrusion = overlap, worst = p;
                }
            }
            arc += len;
        }
    }
    CAPTURE(worst.x);
    CAPTURE(worst.y);
    MESSAGE("natural terrain originally crosses pavement by ", intrusion, " m");
    REQUIRE(intrusion > 0.25);
    REQUIRE(mesh.covered(worst, Material::Asphalt));
    CHECK(land.ground(worst) < mesh.top);
    const auto cell = grid::cellAt(worst.x, worst.y);
    phys::World world;
    for (int z = -1; z <= 1; ++z)
        for (int x = -1; x <= 1; ++x)
            world.addStatic(gen::cellColliders(mesh.plan, {cell.x + x, cell.z + z}));
    CHECK(std::abs(world.groundBelow(worst.x, worst.y, mesh.top + 10, mesh.top - 10) - mesh.top) < .07f);
}

TEST_CASE("window jump crosses a raised sill from rest with no movement input") {
    gen::Placement home;
    home.type=gen::BuildingType::Villa;
    home.seed=42;
    home.lot={{-25,-24},{25,24}};
    home.forward={.6f,.8f};
    const auto plan=gen::interiorPlan(home,{1250000.,-2200000.}).value();
    const auto& f=plan.floors.back();
    const auto wall=footprintWalls(f.bounds.min,f.bounds.max,f.base)[2];
    const auto bays=repeatAlong(wall.width-2.f*f.facade.corner,f.facade.bay);
    const float x=f.facade.corner+bays.centre(bays.count/2);
    const float y=plan.floors.size()>1 ? 0.f : plan.door.y-f.base;
    for (float distance : {.56f,1.f,1.48f}) for (float offset : {0.f,.58f}) {
        CAPTURE(distance);
        CAPTURE(offset);
        auto p=plan;
        phys::World world;
        auto bodies=world.addStatic(gen::interiorShell(p).collision);
        phys::Player player(world,p.world(wall.frame.at(x+offset,y+.01f,-distance)));
        const auto step=[&] { player.step({},phys::World::kStep); world.step(); };
        for (int i=0;i<8;++i) step();
        REQUIRE(player.onGround());
        CHECK_FALSE(WindowJump::nearby(p,player,world));
        REQUIRE(p.breakWindow(p.world(wall.frame.at(x,1.4f,-.1f))));
        world.remove(bodies);
        bodies=world.addStatic(gen::interiorShell(p).collision);
        auto jump=WindowJump::nearby(p,player,world);
        REQUIRE(jump);
        CHECK(jump->paneIndex==0);
        float peak=0.f;
        for (int i=0;i<60;++i) {
            if (jump && !jump->step(player,p)) jump.reset();
            if (!jump) player.step({},phys::World::kStep);
            world.step();
            peak=std::max(peak,p.local(player.position()).y-f.base-y);
        }
        CHECK(peak>.4f);
        CHECK(p.local(player.position()).z<f.bounds.min.y-.85f);
        CHECK(player.velocity().y<0.f);
        world.remove(bodies);
    }
}

TEST_CASE("window jump ignores the entrance and positions away from the glass") {
    gen::Placement home;
    home.type=gen::BuildingType::Villa;
    home.seed=42;
    home.lot={{-25,-24},{25,24}};
    auto p=gen::interiorPlan(home,{0,0}).value();
    phys::World world;
    auto bodies=world.addStatic(gen::interiorShell(p).collision);
    for (float distance : {.89f,2.1f}) {
        phys::Player player(world,p.world(p.door+glm::vec3(0,.01f,-distance)));
        for (int i=0;i<8;++i) {
            player.step({},phys::World::kStep);
            world.step();
        }
        REQUIRE(player.onGround());
        CHECK_FALSE(WindowJump::nearby(p,player,world));
    }
    world.remove(bodies);
}

#include "parcel_collision.hpp"
