#include "crash.hpp"
#include "vehicle.hpp"
#include "vehicle_draw.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <doctest.h>

#include <algorithm>
#include <cmath>

TEST_CASE("crash kicks: a dead straight head-on collision throws both cars up and apart") {
    phys::World world;
    JPH::BodyCreationSettings ground(new JPH::BoxShape(JPH::Vec3(100.0f, 1.0f, 100.0f)), JPH::RVec3(0.0f, -1.0f, 0.0f),
                                     JPH::Quat::sIdentity(), JPH::EMotionType::Static, phys::layers::kStatic);
    world.bodies().CreateAndAddBody(ground, JPH::EActivation::DontActivate);
    const gen::CarSpec spec = gen::carSpec(gen::Model::Sedan);
    // Facing each other along z, exactly in line.
    phys::Vehicle a(world, spec, {0.0f, 0.0f, -10.0f}, 0.0f), b(world, spec, {0.0f, 0.0f, 10.0f}, 3.14159265f);
    for (int i = 0; i < 60; ++i) world.step(), a.afterStep(), b.afterStep();  // settle on the springs
    const float rest = a.position().y;
    world.bodies().SetLinearVelocity(a.id(), JPH::Vec3(0.0f, 0.0f, 12.0f));
    world.bodies().SetLinearVelocity(b.id(), JPH::Vec3(0.0f, 0.0f, -12.0f));
    phys::CrashKicks kicks;
    float highA = 0.0f, highB = 0.0f;
    for (int i = 0; i < 180; ++i) {
        world.step(), a.afterStep(), b.afterStep();
        kicks.apply(world, phys::World::kStep);
        highA = std::max(highA, a.position().y - rest), highB = std::max(highB, b.position().y - rest);
    }
    MESSAGE("kicks ", kicks.kicks(), ", up ", highA, " / ", highB, ", aside ", a.position().x, " / ", b.position().x);
    CHECK(kicks.kicks() >= 2);
    CHECK(highA > 0.25f);
    CHECK(highB > 0.25f);
    CHECK(a.position().x * b.position().x < 0.0f);  // apart, to opposite sides
    CHECK(std::abs(a.position().x - b.position().x) > 0.5f);
}

TEST_CASE("vehicle: a shot tyre goes flat and that corner sags") {
    phys::World world;
    JPH::BodyCreationSettings ground(new JPH::BoxShape(JPH::Vec3(50.0f, 1.0f, 50.0f)), JPH::RVec3(0.0f, -1.0f, 0.0f),
                                     JPH::Quat::sIdentity(), JPH::EMotionType::Static, phys::layers::kStatic);
    world.bodies().CreateAndAddBody(ground, JPH::EActivation::DontActivate);
    const gen::CarSpec spec = gen::carSpec(gen::Model::Sedan);
    phys::Vehicle car(world, spec, {0.0f, 0.0f, 0.0f}, 0.0f);
    for (int i = 0; i < 60; ++i) world.step(), car.afterStep();
    // A ray from the side at the front-left wheel (+x, +z in the car's frame) finds it.
    const glm::vec3 hub = glm::vec3(car.body(1.0f) * car.wheels()[0][3]);
    const int w = car.wheelOnRay(hub + glm::vec3(5.0f, 0.0f, 0.0f), {-1.0f, 0.0f, 0.0f}, 10.0f);
    CHECK(w == 0);
    car.puncture(w);
    for (int i = 0; i < 90; ++i) world.step(), car.afterStep();
    CHECK(car.flat(0));
    const glm::vec3 after = glm::vec3(car.body(1.0f) * car.wheels()[0][3]);
    MESSAGE("hub ", hub.y, " -> ", after.y);
    CHECK(after.y < hub.y - 0.05f);
    // Drawn flat: its joint carries the sag and rolling radius (the others none), and they
    // survive the move into render space while the wheel's placement moves as usual.
    std::array<glm::mat4, 4> joints;
    const glm::mat4 body = car.body(1.0f);
    car.wheelJoints(body, joints.data());
    CHECK(joints[0][0][3] == doctest::Approx(spec.wheelR * (1.0f - phys::Vehicle::kFlatRadius)));
    CHECK(joints[0][1][3] == doctest::Approx(spec.wheelR * phys::Vehicle::kFlatRadius));
    for (int i = 1; i < 4; ++i) CHECK(joints[std::size_t(i)][0][3] == 0.0f);
    const glm::mat4 moved = movedJoint(joints[0], {10.0f, 0.0f, -5.0f});
    CHECK(moved[0][3] == joints[0][0][3]);
    CHECK(moved[1][3] == joints[0][1][3]);
    CHECK(glm::vec3(moved[3]) == glm::vec3(joints[0][3]) + glm::vec3(10.0f, 0.0f, -5.0f));
    CHECK(glm::vec3(moved[0]) == glm::vec3(joints[0][0]));  // the rotation as it was
}
