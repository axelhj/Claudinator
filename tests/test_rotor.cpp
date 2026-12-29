#include "aircraft.hpp"
#include "gen/aircraft.hpp"
#include "gen/airfield.hpp"
#include "mesh_checks.hpp"
#include "planes.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <cmath>
#include <cstdio>
namespace {

bool run(phys::World& w, phys::Aircraft& a, const phys::FlightInput& in, float seconds) {
    for (int i = 0; i < int(seconds * 60.0f); ++i) {
        if (i % 4 == 0) a.fly(in, 4.0f * phys::World::kStep);
        w.step();
        a.afterStep();
        if (a.crashed()) return false;
    }
    return true;
}

}

TEST_CASE("helicopter cyclic stays usable through loops and barrel rolls") {
    const auto& land = plan42().island();
    for (bool roll : {false, true}) {
        phys::World world;
        phys::Aircraft heli(world, gen::Craft::Heli, land, {0, 1000, 0}, 0.0f);
        REQUIRE(run(world, heli, {.piloted = true}, 6.0f));
        // Demand full rotor power through the inversion.
        const phys::FlightInput input{.throttle = 1.f, .pitch = float(!roll), .roll = float(roll), .piloted = true};
        const float initialAltitude = heli.position().y;
        bool poweredBank = false, poweredInversion = false, recovered = false;
        float lowest = 1.0f;
        for (int i = 0; i < 65 && !recovered; ++i) {
            const auto prior = heli.velocity();
            REQUIRE(run(world, heli, input, .1f));
            const auto velocityChange = heli.velocity() - prior;
            const float up = heli.body(1.0f)[1].y;
            lowest = std::min(lowest, up);
            recovered = lowest < -.95f && up > .95f;
            if (roll && i == 1) CHECK((up > .97f && heli.velocity().x < -.08f));
            poweredBank |= std::abs(up) < .15f && velocityChange.y < -.65f
                && std::abs(roll ? velocityChange.x : velocityChange.z) > 1.6f;
            poweredInversion |= up < -.97f && velocityChange.y < -2.3f;
        }
        CHECK(recovered);
        CHECK(poweredBank);
        CHECK(poweredInversion);
        CHECK(heli.position().y < initialAltitude - 15.0f);
        REQUIRE(run(world, heli, {.throttle = 1.0f, .piloted = true}, 3.0f));
        CHECK(heli.velocity().y > 5.0f);
    }
}
TEST_CASE("sideways flight needs counter-roll and added collective") {
    for (float side : {-1.0f, 1.0f}) {
        phys::World world;
        phys::Aircraft h(world, gen::Craft::Heli, plan42().island(), {0, 1000, 0}, 0.0f);
        REQUIRE(run(world, h, {.piloted = true}, 6.0f));
        REQUIRE(run(world, h, {.roll = side, .piloted = true}, .4f));
        REQUIRE(run(world, h, {.piloted = true}, .65f));
        const float bank = side * h.body(1.0f)[0].y, y = h.position().y;
        REQUIRE(run(world, h, {.piloted = true}, 2.0f));
        CHECK(side * h.body(1.0f)[0].y > bank + .03f);
        CHECK(h.position().y < y - 1.0f);
        CHECK(side * h.velocity().x < -5.0f);
        REQUIRE(run(world, h, {.throttle = .65f, .roll = -side, .piloted = true}, .45f));
        CHECK(std::abs(h.body(1.0f)[0].y) < bank);
        // Level the disc, then keep the collective in until the sink arrests.
        REQUIRE(run(world, h, {.throttle = .65f, .piloted = true}, .60f));
        CHECK(h.velocity().y > 0);
    }
}

TEST_CASE("rotor thrust resolves into vertical and horizontal components at neutral collective") {
    const auto& land=plan42().island();
    for (bool bank:{false,true}) for (float degrees:{-45.f,30.f,60.f,90.f}) {
        CAPTURE(bank); CAPTURE(degrees);
        phys::World w;
        phys::Aircraft h(w,gen::Craft::AttackHeli,land,{0,1500,0},0.f);
        h.teleport({0,1500,0});
        REQUIRE(run(w,h,{.piloted=true},2.f));
        const float angle=glm::radians(degrees);
        const auto axis=bank ? JPH::Vec3::sAxisZ() : JPH::Vec3::sAxisX();
        // One step samples the new rotor direction. Its force then acts
        // over exactly one fixed timestep, before airspeed builds up.
        w.bodies().SetRotation(h.id(),JPH::Quat::sRotation(axis,angle),JPH::EActivation::Activate);
        REQUIRE(run(w,h,{.piloted=true},phys::World::kStep));
        const auto before=h.velocity();
        REQUIRE(run(w,h,{.piloted=true},phys::World::kStep));
        const auto a=(h.velocity()-before)/phys::World::kStep;
        CHECK(std::abs(a.y-9.81f*(std::cos(angle)-1.f))<.13f);
        CHECK(std::abs((bank ? -a.x : a.z)-9.81f*std::sin(angle))<.13f);
        if (!bank && degrees==90.f) {
            const float top=h.position().y;
            REQUIRE(run(w,h,{.piloted=true},2.f));
            CHECK(h.position().y<top-16.f);
            CHECK(h.velocity().y < -15.f);
        }
    }
}

TEST_CASE("manual helicopter yaw follows horizontal speed in either direction") {
    const auto& land=plan42().island();
    struct Turn { float x,y,z,scale; }; // Velocity in km/h, fraction of the full yaw rate.
    for (auto type:{gen::Craft::Heli,gen::Craft::AttackHeli}) for (float side:{-1.f,1.f}) {
        for (auto t:{Turn{0,0,0,.35f}, Turn{0,36,0,.35f}, Turn{0,-36,0,.35f},
                     Turn{4,0,0,.35f}, Turn{0,0,-8,.3890625f}, Turn{0,0,12,.475f},
                     Turn{-12,0,16,.60f}, Turn{0,0,-36,.60f}, Turn{36,0,0,.60f}}) {
            CAPTURE(type); CAPTURE(side); CAPTURE(t.x); CAPTURE(t.y); CAPTURE(t.z);
            phys::World w;
            phys::Aircraft h(w,type,land,{0,1500,0},0.f);
            h.teleport({0,1500,0});
            w.bodies().SetLinearVelocity(h.id(),JPH::Vec3(t.x,t.y,t.z)/3.6f);
            REQUIRE(run(w,h,{.rudder=side,.piloted=true},1.f));
            const float yaw=w.bodies().GetAngularVelocity(h.id()).GetY();
            // The body damps rotation slightly as the rotor approaches the target.
            CHECK(-side*yaw/h.spec().yawRate == doctest::Approx(t.scale).epsilon(.03));
        }
    }
}

TEST_CASE("helicopter flight hold trims altitude, ground speed and heading until an override") {
    const auto& land=plan42().island();
    for (auto type:{gen::Craft::Heli,gen::Craft::AttackHeli}) {
        phys::World w;
        phys::Aircraft h(w,type,land,{0,1500,0},-3.1f);
        CHECK_FALSE(h.toggleHover());
        h.teleport({0,1500,0});
        REQUIRE(run(w,h,{.pitch=-1.f,.roll=.38f,.rudder=.2f,.piloted=true},.4f));
        REQUIRE(run(w,h,{.piloted=true},2.f));
        const glm::vec2 speed(h.velocity().x,h.velocity().z);
        const float height=h.position().y;
        const auto direction=[&] { return glm::normalize(glm::vec2(h.forward().x,h.forward().z)); };
        const auto initial=direction();
        REQUIRE(glm::length(speed)>8.f);
        REQUIRE(h.toggleHover());
        REQUIRE(run(w,h,{.piloted=true},8.f));
        CHECK(h.flightHold());
        CHECK(std::abs(h.position().y-height)<.25f);
        CHECK(std::abs(h.velocity().y)<.1f);
        CHECK(glm::distance(speed,glm::vec2(h.velocity().x,h.velocity().z))<.15f);
        CHECK(glm::distance(initial,direction())<.005f);
        REQUIRE(run(w,h,{.rudder=1,.piloted=true},.15f));
        CHECK_FALSE(h.flightHold());
        REQUIRE(h.toggleHover());
        CHECK_FALSE(h.toggleHover());
        REQUIRE(h.toggleHover());
        h.teleport({100,1500,0});
        CHECK_FALSE(h.flightHold());
        REQUIRE(h.toggleHover());
        REQUIRE(run(w,h,{},.1f));
        CHECK_FALSE(h.flightHold());
    }
}
