#include "aircraft.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>

namespace {

struct Rollout {
    terrain::Island land{42};
    phys::World world;
    phys::Aircraft plane;
    explicit Rollout(gen::Craft kind) : plane(world,kind,land,{0,100,0},0) {
        land.setGroundProfile([](std::uint64_t,glm::dvec2) { return 100.; });
    }
    void step(phys::FlightInput input) {
        input.piloted = true;
        plane.fly(input,phys::World::kStep);
        world.step();
        plane.afterStep();
    }
    void speed(float metresPerSecond,float sink=0) {
        world.bodies().SetLinearVelocity(plane.id(),JPH::Vec3(0,-sink,metresPerSecond));
    }
};

}

TEST_CASE("fixed-wing idle and Space coast on wheels, reverse brakes to a stop before backing") {
    for (auto type : {gen::Craft::Cessna,gen::Craft::Jet,gen::Craft::Fighter}) {
        CAPTURE(int(type));
        const auto coast = [&](bool space) {
            Rollout r(type);
            for (int i=0; i<60; ++i) r.step({});
            r.speed(10.f);
            for (int i=0; i<60; ++i) r.step({.brake=space});
            CHECK(r.plane.onGround());
            CHECK_FALSE(r.plane.crashed());
            return r.plane.velocity().z;
        };
        const float free = coast(false);
        CHECK(free > 8.f);
        CHECK(coast(true) == doctest::Approx(free));

        Rollout r(type);
        for (int i=0; i<60; ++i) r.step({});
        r.speed(10.f);
        float speedAtReverse = 100.f;
        for (int i=0; i<240; ++i) {
            const float before = r.plane.velocity().z;
            r.step({.throttle=-1});
            if (i==59) CHECK(r.plane.velocity().z < free-1.7f);
            if (r.plane.power()<0 && speedAtReverse==100.f) speedAtReverse = before;
        }
        CHECK(std::abs(speedAtReverse)<.2f);
        CHECK(r.plane.velocity().z < -.25f);
        CHECK_FALSE(r.plane.crashed());
    }
}

TEST_CASE("the high-wing prop plane keeps its propeller above the runway on touchdown and braking") {
    for (float pitch : {-3.f,0.f,6.f,-20.f}) for (bool brake : {false,true}) {
        CAPTURE(pitch);
        CAPTURE(brake);
        Rollout r(gen::Craft::Cessna);
        auto& bodies = r.world.bodies();
        const auto id = r.plane.id();
        bodies.SetPosition(id,{0,102,0},JPH::EActivation::Activate);
        // Build approach speed in increments below the impact detector.
        for (float speed=10; speed<=60; speed+=10) {
            r.speed(speed);
            r.step({});
        }
        REQUIRE_FALSE(r.plane.crashed());
        const auto attitude = JPH::Quat::sRotation(JPH::Vec3::sAxisX(),-glm::radians(pitch));
        bodies.SetPositionAndRotation(id,{0,100.45,0},attitude,JPH::EActivation::Activate);
        r.speed(59.f,3.f);
        float clearance = 100.f;
        for (int i=0; i<660 && !r.plane.crashed(); ++i) {
            r.step({.throttle=brake ? -1.f : 0.f});
            const auto tip = r.plane.worldPoint(r.plane.spec().probes[0]);
            clearance = std::min(clearance,float(tip.y-100.));
        }
        if (pitch < -10.f) {
            CHECK(r.plane.crashed());
            continue;
        }
        CHECK_FALSE(r.plane.crashed());
        CHECK(r.plane.onGround());
        CHECK(clearance > .04f);
        if (brake) CHECK(r.plane.velocity().z < .2f);
    }
}
