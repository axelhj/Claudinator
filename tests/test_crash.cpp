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
                                                  
    phys::Vehicle a(world, spec, {0.0f, 0.0f, -10.0f}, 0.0f), b(world, spec, {0.0f, 0.0f, 10.0f}, 3.14159265f);
    for (int i = 0; i < 60; ++i) world.step(), a.afterStep(), b.afterStep();                          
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
    CHECK(a.position().x * b.position().x < 0.0f);                             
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
                                                                                        
    const glm::vec3 hub = glm::vec3(car.body(1.0f) * car.wheels()[0][3]);
    const int w = car.wheelOnRay(hub + glm::vec3(5.0f, 0.0f, 0.0f), {-1.0f, 0.0f, 0.0f}, 10.0f);
    CHECK(w == 0);
    car.puncture(w);
    for (int i = 0; i < 90; ++i) world.step(), car.afterStep();
    CHECK(car.flat(0));
    const glm::vec3 after = glm::vec3(car.body(1.0f) * car.wheels()[0][3]);
    MESSAGE("hub ", hub.y, " -> ", after.y);
    CHECK(after.y < hub.y - 0.05f);
                                                                                           
                                                                                     
    std::array<glm::mat4, 4> joints;
    const glm::mat4 body = car.body(1.0f);
    car.wheelJoints(body, joints.data());
    CHECK(joints[0][0][3] == doctest::Approx(spec.wheelR * (1.0f - phys::Vehicle::kFlatRadius)));
    CHECK(joints[0][1][3] == doctest::Approx(spec.wheelR * phys::Vehicle::kFlatRadius));
    for (int i = 1; i < 4; ++i) CHECK(joints[std::size_t(i)][0][3] == 0.0f);
    const auto flat = wheelTransform(joints[0]);
    CHECK(flat[3] == joints[0][3]);
    CHECK(glm::length(glm::vec3(flat[0].y,flat[1].y,flat[2].y)) == doctest::Approx(phys::Vehicle::kFlatRadius));
    const glm::mat4 moved = movedJoint(joints[0], {10.0f, 0.0f, -5.0f});
    CHECK(moved[0][3] == joints[0][0][3]);
    CHECK(moved[1][3] == joints[0][1][3]);
    CHECK(glm::vec3(moved[3]) == glm::vec3(joints[0][3]) + glm::vec3(10.0f, 0.0f, -5.0f));
    CHECK(glm::vec3(moved[0]) == glm::vec3(joints[0][0]));                           
}

TEST_CASE("a punctured car at rest keeps a stable hub and body under the parking brake") {
    phys::World world;
    JPH::BodyCreationSettings ground(new JPH::BoxShape(JPH::Vec3(50,1,50)), JPH::RVec3(0,-1,0),
                                     JPH::Quat::sIdentity(), JPH::EMotionType::Static, phys::layers::kStatic);
    world.bodies().CreateAndAddBody(ground, JPH::EActivation::DontActivate);
    for (auto model : {gen::Model::Sedan,gen::Model::Coupe,gen::Model::Van}) {
        phys::Vehicle car(world,gen::carSpec(model),{0,0,0},0.f);
        for (int wheel : {0,3,1,2}) {
            car.puncture(wheel);
            float motion=0.f;
            glm::mat4 rest;
            for (int step=0; step<240; ++step) {
                car.drive({.handbrake=true,.brake=true},phys::World::kStep);
                world.step();
                car.afterStep();
                auto body=car.visualBody(1.f);
                if (step==120) rest=body;
                if (step>120)
                    for (int i=0;i<4;++i) motion=std::max(motion,glm::length(body[i]-rest[i]));
            }
            CAPTURE(wheel);
            CAPTURE(int(model));
            MESSAGE(wheel, " motion ", motion, " speed ", glm::length(car.velocity()), " roll ", car.body(1.f)[0].y);
            CHECK(motion<.005f);
        }
    }
}

#include "cars.hpp"

TEST_CASE("a road tyre blocks the ray at its front surface regardless of car order") {
    phys::World world;
    const auto spec=gen::carSpec(gen::Model::Sedan);
    phys::Vehicle near(world,spec,{0,0,0},0.f),far(world,spec,{-4,0,0},0.f);
    const auto hub=glm::vec3(near.body(1.f)*near.wheels()[0][3]);
    const auto eye=hub+glm::vec3(5,0,0);
    const glm::vec3 dir(-1,0,0);
    const auto entry=5.f-spec.wheelR;
    CHECK(near.wheelOnRay(eye,dir,entry-.01f)==-1);
    CHECK(near.wheelOnRay(eye,dir,entry+.01f)==0);
    std::array<phys::Vehicle*,2> cars{&far,&near};
    for (int i=0;i<2;++i) {
        const auto hit=phys::Vehicle::nearestWheel(cars,eye,dir,12.f);
        REQUIRE(hit);
        CHECK(hit->car==&near);
        CHECK(hit->distance==doctest::Approx(entry));
        std::swap(cars[0],cars[1]);
    }
}

TEST_CASE("obstacles report abandoned car motion and identify the driver across levels") {
    phys::World world;
    Cars cars(world);
    const auto model=gen::Model::Sedan;
    const auto spec=gen::carSpec(model);
    for (int i=0;i<2;++i) {
        auto body=std::make_unique<phys::Vehicle>(world,spec,glm::dvec3(0,8*i,0),0.f);
        world.bodies().SetLinearVelocity(body->id(),JPH::Vec3(0,0,6.f+i));
        cars.adopt(std::move(body),model,{},i==1);
    }
    std::vector<traffic::Obstacle> out;
    cars.obstacles(out);
    REQUIRE(out.size()==2);
    CHECK_FALSE(out[0].playerDriven);
    CHECK(out[0].vel.y==6.f);
    CHECK(out[1].playerDriven);
    CHECK(out[1].vel.y==7.f);
}
