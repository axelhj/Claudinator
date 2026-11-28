#include "aircraft.hpp"
#include "gen/aircraft.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <cmath>
#include <cstdio>

namespace {

// Steps the world and the aircraft for `seconds` with `in`; false if it crashed meanwhile.
bool run(phys::World& w, phys::Aircraft& a, const phys::FlightInput& in, float seconds) {
    for (int i = 0; i < int(seconds * 60.0f); ++i) {
        if (i % 4 == 0) a.fly(in, 4.0f * phys::World::kStep);
        w.step();
        a.afterStep();
        if (a.crashed()) return false;
    }
    return true;
}

}  // namespace

TEST_CASE("aircraft meshes: valid, a body, gear, a propeller on the Cessna only") {
    for (const gen::Craft c : {gen::Craft::Cessna, gen::Craft::Jet, gen::Craft::Fighter}) {
        CAPTURE(int(c));
        const auto body = gen::craftBody(c), gear = gen::craftGear(c), prop = gen::craftProp(c);
        CHECK(body.size() > 100);
        CHECK(gear.size() > 30);
        CHECK(prop.empty() == (c != gen::Craft::Cessna));
        for (const auto* m : {&body, &gear, &prop}) {
            if (m->empty()) continue;
            CHECK(m->size() % 3 == 0);
            mesh_checks::checkValid(*m, 0.3f);
        }
        // The wheels stand on y = 0 at the gear's contact points.
        float lowest = 1e9f;
        for (const Vertex& v : gear) lowest = std::min(lowest, v.pos.y);
        CHECK(lowest == doctest::Approx(0.0f).epsilon(0.02));
    }
}

TEST_CASE("flying: rests on its gear, takes off within the runway, climbs, nears top speed, crashes into the ground") {
    const town::Plan& plan = plan42();
    REQUIRE(plan.airfields().size() == 2);
    const town::Airfield& base = plan.airfields()[1];
    for (const gen::Craft c : {gen::Craft::Cessna, gen::Craft::Jet, gen::Craft::Fighter}) {
        CAPTURE(int(c));
        phys::World world;
        const glm::dvec2 start = base.at(-base.length * 0.5 + 30.0, 0.0);
        const float yaw = std::atan2(float(base.along.x), float(base.along.y));
        phys::Aircraft a(world, c, plan.island(), {float(start.x), float(base.height), float(start.y)}, yaw);
        const gen::CraftSpec& s = a.spec();

        REQUIRE(run(world, a, {}, 2.0f));
        CHECK(glm::length(a.velocity()) < 0.2f);
        CHECK(a.onGround());
        CHECK(a.position().y == doctest::Approx(float(base.height)).epsilon(0.0005));

        // Full throttle; pull up from take-off speed.
        phys::FlightInput in;
        in.throttle = 1.0f;
        float rolled = 0.0f;
        for (int i = 0; i < 60 * 60 && a.onGround(); ++i) {
            in.pitch = glm::length(a.velocity()) > s.vTakeoff * 0.9f ? 1.0f : 0.0f;
            REQUIRE(run(world, a, in, 1.0f / 60.0f));
            rolled = float(glm::length(glm::dvec2(a.position().x, a.position().z) - start));
        }
        MESSAGE("craft " << int(c) << " off the ground after " << rolled << " m at " << glm::length(a.velocity()) * 3.6f << " km/h");
        CHECK_FALSE(a.onGround());
        CHECK(rolled < (c == gen::Craft::Fighter ? 900.0f : 1050.0f));  // the airstrip's runway from its end

        // Climb away, the gear up, then level off at full throttle.
        in.pitch = 0.3f;
        CHECK(run(world, a, in, 3.0f));
        a.toggleGear();
        in.pitch = 0.0f;
        CHECK(run(world, a, in, 4.0f));
        CHECK(a.altitude() > 30.0f);
        CHECK(a.gear() < 0.01f);
        // Up to 1.5 km over the field (clear of the hills), then the nose held level for 90 s.
        for (int i = 0; i < 300 * 4 && a.position().y < float(base.height) + 1500.0f; ++i) {
            in.pitch = std::clamp((0.2f - a.forward().y) * 8.0f, -1.0f, 1.0f);
            if (!run(world, a, in, 0.25f)) break;
        }
        CHECK(a.position().y > float(base.height) + 1500.0f);
        for (int i = 0; i < 90 * 4; ++i) {
            in.pitch = std::clamp(-a.forward().y * 8.0f, -1.0f, 1.0f);
            if (!run(world, a, in, 0.25f)) break;
        }
        const float speed = glm::length(a.velocity());
        MESSAGE("craft " << int(c) << " level at " << speed * 3.6f << " km/h, " << a.altitude() << " m up");
        CHECK_FALSE(a.crashed());
        CHECK(speed > 0.75f * s.vMax);
        CHECK(speed < 1.05f * s.vMax);

        // Nose down into the ground.
        in.pitch = -1.0f;
        in.throttle = 0.0f;
        run(world, a, in, 120.0f);
        CHECK(a.crashed());
    }
}
