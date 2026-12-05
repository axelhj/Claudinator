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
    for (const gen::Craft c : {gen::Craft::Cessna, gen::Craft::Jet, gen::Craft::Fighter, gen::Craft::Heli}) {
        CAPTURE(int(c));
        const auto body = gen::craftBody(c), prop = gen::craftProp(c);
        auto gear = gen::craftGear(c);
        if (c != gen::Craft::Heli)
            for (int i = 0; i < gen::kCraftWheels; ++i) {
                const auto tyre = gen::craftTyre(gen::craftWheel(gen::craftSpec(c), i));
                gear.insert(gear.end(), tyre.begin(), tyre.end());
            }
        CHECK(body.size() > 100);
        CHECK(gear.size() > 30);
        CHECK(prop.empty() == (c != gen::Craft::Cessna && c != gen::Craft::Heli));
        for (const auto* m : std::array<const std::vector<Vertex>*, 3>{&body, &gear, &prop}) {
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

TEST_CASE("aircraft: an exposed tyre can deflate and retracted tyres are out of the way") {
    phys::World world;
    const auto& island = plan42().island();
    phys::Aircraft a(world, gen::Craft::Cessna, island, {0.0, 1300.0, 0.0}, 0.0f);
    const auto tyre = gen::craftWheel(a.spec(), 1);
    const auto axle = glm::vec3(a.worldPoint(tyre.axle()));
    const glm::vec3 from = axle + glm::vec3(3.0f, tyre.radius * .8f, 0);
    constexpr glm::vec3 left(-1.0f, 0, 0);
    float reach = 2.5f;
    CHECK(a.wheelOnRay(from, left, reach) == -1);
    reach = 4.0f;
    REQUIRE(a.wheelOnRay(from, left, reach) == 1);
    CHECK(reach == doctest::Approx(3.0f - tyre.halfWidth));
    a.puncture(1);
    CHECK(a.flat(1));
    CHECK_FALSE(a.flat(0));
    CHECK_FALSE(a.flat(2));
    reach = 4.0f;
    CHECK(a.wheelOnRay(from, left, reach) == -1);
    const auto com = world.bodies().GetCenterOfMassPosition(a.id());
    CHECK(com.GetY() - a.precisePosition().y == doctest::Approx(a.spec().wingCentre.y));
    a.toggleGear();
    a.fly({}, 2.0f);
    reach = 4.0f;
    CHECK(a.wheelOnRay(axle + glm::vec3(3, 0, 0), left, reach) == -1);
}

TEST_CASE("flying: rests on its gear, takes off within the runway, climbs, nears top speed, crashes into the ground") {
    const town::Plan& plan = plan42();
    const auto baseIt = std::find_if(plan.airfields().begin(), plan.airfields().end(),
                                     [](const town::Airfield& a) { return a.military; });
    REQUIRE(baseIt != plan.airfields().end());
    const town::Airfield& base = *baseIt;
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

        // Full stick back and rudder at top speed: the nose turns no faster than the path can
        // follow, so they stay together (no swinging round off the course).
        float apart = 0.0f;
        in.pitch = 1.0f, in.rudder = 1.0f;
        for (int i = 0; i < 8; ++i) {
            run(world, a, in, 0.25f);
            const glm::vec3 f = glm::vec3(a.body(1.0f)[2]);
            apart = std::max(apart, std::acos(std::clamp(glm::dot(f, glm::normalize(a.velocity())), -1.0f, 1.0f)));
        }
        in.rudder = 0.0f;
        MESSAGE("craft " << int(c) << ": nose and path at most " << apart * 57.3f << " deg apart in a hard pull");
        CHECK(apart < 0.35f);
        if (c == gen::Craft::Cessna) {
            glm::vec2 heading(a.forward().x, a.forward().z);
            heading = glm::normalize(heading);
            in.rudder = 1.0f;
            for (int j = 0; j < 60; ++j) {
                in.pitch = std::clamp((-0.02f - a.forward().y) * 8.0f, -1.0f, 1.0f);
                REQUIRE(run(world, a, in, .25f));
            }
            const auto post = glm::normalize(glm::vec2(a.forward().x, a.forward().z));
            const float swept = glm::degrees(std::acos(std::clamp(glm::dot(heading, post), -1.0f, 1.0f)));
            MESSAGE("rudder-only heading change ", swept, " degrees");
            CHECK(swept > 38.0f);
            CHECK(swept < 65.0f);
            in.rudder = 0.0f;
        }
        const float coastStart = glm::length(glm::vec2(a.velocity().x, a.velocity().z));
        in.throttle = -1.0f;
        for (int i = 0; i < 32; ++i) {
            in.pitch = std::clamp((-0.05f - a.forward().y) * 8.0f, -1.0f, 1.0f);
            REQUIRE(run(world, a, in, .25f));
        }
        CHECK(a.throttle() == 0.0f);
        CHECK(glm::length(glm::vec2(a.velocity().x, a.velocity().z)) < .83f * coastStart);

        // Nose held well down (a full stick would loop) into the ground.
        in.throttle = 0.0f;
        for (int i = 0; i < 120 * 4 && !a.crashed(); ++i) {
            in.pitch = std::clamp((-0.7f - a.forward().y) * 8.0f, -1.0f, 1.0f);
            run(world, a, in, 0.25f);
        }
        CHECK(a.crashed());
    }
}

TEST_CASE("news station: on a roomy flat plot of the home town, its pad clear; the helicopter hovers, flies, lands") {
    const town::Plan& plan = plan42();
    REQUIRE(plan.station().has_value());
    const town::Station& st = *plan.station();
    const town::Plot& plot = plan.plots()[std::size_t(st.plot)];
    MESSAGE("station at " << st.centre.x << ", " << st.centre.y << " front " << st.front.x << ", " << st.front.y << " base " << st.base
                          << " door " << st.door().x << ", " << st.door().z);
    CHECK(plot.news);
    CHECK(plot.hood == 0);
    CHECK(glm::length(st.centre) > 250.0);
    CHECK(glm::length(st.centre) < 600.0);
    CHECK(st.halfW >= 7.5);
    CHECK(st.halfD >= 7.5);
    const glm::dvec2 hut = st.hut();
    CHECK(glm::length(hut - st.pad()) > 6.5);  // the rotor (5 m) clears the hut
    {  // the lift: door to roof and back
        phys::World w;
        const Planes planes(w, plan);
        const auto up = planes.lift(st.door() + glm::vec3(0.5f, 0.0f, 0.0f)), down = planes.lift(st.exit());
        REQUIRE(up.has_value());
        REQUIRE(down.has_value());
        CHECK(up->y == doctest::Approx(float(st.roof())));
        CHECK(glm::length(*down - st.door()) < 0.01f);
        CHECK_FALSE(planes.lift(st.door() + glm::vec3(5.0f, 0.0f, 0.0f)).has_value());
    }

    // On a flat floor at the roof's height: spool up, climb, hover, fly, land.
    phys::World world;
    gen::CellColliders floor;
    floor.cell = grid::cellAt(st.centre.x, st.centre.y);
    const glm::dvec2 o = grid::cellOrigin(floor.cell);
    const float y = float(st.roof());
    const float k = float(grid::kCellSize);
    floor.triangles = {{0, y, 0}, {0, y, k}, {k, y, 0}, {k, y, 0}, {0, y, k}, {k, y, k}};
    world.addStatic(floor);
    const glm::dvec2 pad = st.pad();
    phys::Aircraft h(world, gen::Craft::Heli, plan.island(), {float(pad.x), y, float(pad.y)}, 0.0f);
    (void)o;
    phys::FlightInput in;
    in.piloted = true;
    REQUIRE(run(world, h, in, 4.0f));
    CHECK(h.onGround());
    CHECK(h.throttle() > 0.99f);
    CHECK(glm::length(h.velocity()) < 0.3f);
    in.throttle = 1.0f;
    REQUIRE(run(world, h, in, 15.0f));  // 100 m up, over the hills inland
    CHECK_FALSE(h.onGround());
    CHECK(h.velocity().y == doctest::Approx(phys::Aircraft::kHeliClimb).epsilon(0.1));
    in.throttle = 0.0f;
    REQUIRE(run(world, h, in, 5.0f));
    CHECK(std::abs(h.velocity().y) < 0.3f);  // let go: it holds its height
    const float hover = h.position().y;
    in.pitch = -1.0f;  // nose down: forward, for 2 km
    REQUIRE(run(world, h, in, 30.0f));
    const float speed = glm::length(glm::vec2(h.velocity().x, h.velocity().z));
    MESSAGE("helicopter top speed " << speed * 3.6f << " km/h, " << h.position().y - hover << " m from the hover height");
    CHECK(speed > 0.9f * h.spec().vMax);
    CHECK(speed < 1.05f * h.spec().vMax);
    CHECK(std::abs(h.position().y - hover) < 15.0f);
    in.pitch = 0.0f;  // let go: it holds its tilt, still flying on (no hover hold)
    REQUIRE(run(world, h, in, 5.0f));
    CHECK(glm::length(glm::vec2(h.velocity().x, h.velocity().z)) > 0.8f * h.spec().vMax);
    for (int i = 0; i < 60 * 40 && glm::length(h.velocity()) > 1.0f; ++i) {  // the pilot brakes to a hover
        const glm::vec3 f = glm::vec3(h.body(1.0f)[2]), v = h.velocity();
        const float along = glm::dot(glm::vec2(v.x, v.z), glm::normalize(glm::vec2(f.x, f.z)));
        in.pitch = std::clamp(along * 0.08f - std::asin(std::clamp(f.y, -1.0f, 1.0f)) * 2.0f, -1.0f, 1.0f);
        REQUIRE(run(world, h, in, 1.0f / 60.0f));
    }
    CHECK(glm::length(h.velocity()) < 2.0f);
    in.pitch = 0.0f;
    // Collective right down: it sinks fast (kHeliSink), then softly onto the floor (the roof).
    in.throttle = -1.0f;
    REQUIRE(run(world, h, in, 3.0f));
    CHECK(h.velocity().y < -0.8f * phys::Aircraft::kHeliSink);
    for (int i = 0; i < 60 * 30 && !h.onGround(); ++i) {
        REQUIRE(run(world, h, in, 1.0f / 60.0f));
    }
    CHECK(h.onGround());
    CHECK_FALSE(h.crashed());
}

TEST_CASE("home airfields have three bases, extra civilian strips and one jet") {
    const auto& plan = plan42();
    int bases = 0, civilian = 0, jets = 0;
    for (const auto& a : plan.airfields()) {
        if (a.military) {
            ++bases;
            for (const auto at : gen::barracksOf(a)) {
                const auto world = a.at(at.x, at.y);
                CHECK(a.paved(world));
                CHECK(a.apronTo() - at.y < 15.0);
                CHECK(std::abs(at.x) + 10.0 < town::kApronHalf);
                const auto cell = grid::cellAt(world.x, world.y);
                std::vector<gen::ColliderBox> boxes;
                gen::airfieldBoxes(boxes, plan, cell);
                const auto local = world - grid::cellOrigin(cell);
                CHECK(std::any_of(boxes.begin(), boxes.end(), [&](const gen::ColliderBox& box) {
                    return glm::distance(glm::dvec2(box.centre.x, box.centre.z), local) < .02;
                }));
            }
        } else ++civilian;
        if (a.businessJet) {
            ++jets;
            CHECK_FALSE(a.military);
        }
    }
    MESSAGE(bases << " military airfields and " << civilian << " civilian");
    CHECK(bases == town::kMilitaryBases);
    CHECK(civilian >= town::kExtraCivilianStrips + 1);
    CHECK(jets == 1);
}

TEST_CASE("low-speed aircraft chase camera keeps its heading and precise position near a regional edge") {
    const auto& plan = plan42();
    REQUIRE(plan.station().has_value());
    const auto& station = *plan.station();
    const auto pad = station.pad();
    phys::World world;
    Planes planes(world, plan);
    planes.update({pad.x, station.roof(), pad.y}, [](glm::dvec2) { return true; });
    const auto door = plan.island().ground(pad);
    REQUIRE(planes.enter({pad.x, std::max(door, 0.0), pad.y}));
    const auto* aircraft = planes.flown();
    REQUIRE(aircraft != nullptr);

    const double edge = town::catalogue(42)[1].bounds.half().x;
    const auto place = [&](double x, float pitch) {
        world.bodies().SetPositionAndRotation(aircraft->id(), JPH::RVec3(x, 500.0, -0.02),
            JPH::Quat::sRotation(JPH::Vec3::sAxisX(), pitch), JPH::EActivation::Activate);
        world.bodies().SetLinearVelocity(aircraft->id(), JPH::Vec3(1.2f, 0, 0));
        planes.afterStep();
    };
    Camera camera;
    place(edge - 0.02, -1.56f);
    planes.camera(1.0f, {}, 1.0f / 60.0f, camera);
    const auto before = camera.precisePosition();
    const float yaw = camera.yaw;
    place(edge + 0.02, -1.58f);
    planes.camera(1.0f, {}, 1.0f / 60.0f, camera);
    CHECK(std::abs(camera.yaw - yaw) < 0.01f);
    CHECK(camera.precisePosition().x - before.x == doctest::Approx(0.04).epsilon(0.0001));
    CHECK(glm::distance(camera.precisePosition(), before) < 0.05);

    const glm::dvec3 localDoor(glm::mat3(aircraft->body(1.0f)) * aircraft->spec().door);
    const auto expected = aircraft->precisePosition() + localDoor;
    const auto doorPosition = planes.leave();
    REQUIRE(doorPosition.has_value());
    CHECK(glm::distance(*doorPosition, expected) < 0.001);
}

TEST_CASE("a plane taxis upright, brakes at idle and backs up only on its wheels") {
    const auto& plan = plan42();
    const auto& a = *std::find_if(plan.airfields().begin(), plan.airfields().end(),
                                 [](const town::Airfield& field) { return field.military; });
    const auto spawn = a.at(-a.length * .32, 0.0);
    const glm::vec3 at(float(spawn.x), float(a.height), float(spawn.y));
    const float yaw = float(std::atan2(a.along.x, a.along.y));
    phys::World world;
    phys::Aircraft plane(world, gen::Craft::Jet, plan.island(), at, yaw);
    REQUIRE(run(world, plane, {}, 1.0f));
    REQUIRE(run(world, plane, {.throttle = 1.0f}, .54f));
    REQUIRE(run(world, plane, {}, 6.0f));
    CHECK(glm::length(plane.velocity()) > 8.0f);
    const auto nose = plane.forward();
    REQUIRE(run(world, plane, {.rudder = 1.0f}, 3.8f));
    CHECK(plane.body(1.0f)[1].y > .89f);
    CHECK(plane.onGround());
    CHECK(glm::dot(nose, plane.forward()) < .93f);
    REQUIRE(run(world, plane, {.throttle = -1.0f}, .58f));
    REQUIRE(run(world, plane, {}, 6.0f));
    CHECK(plane.throttle() == 0.0f);
    CHECK(glm::length(plane.velocity()) < .4f);
    REQUIRE(run(world, plane, {.throttle = -1.0f}, 3.5f));
    CHECK(plane.power() == doctest::Approx(-.1f));
    CHECK(glm::dot(plane.velocity(), plane.forward()) < -.7f);
}

TEST_CASE("helicopter cyclic stays usable through loops and barrel rolls") {
    const auto& land = plan42().island();
    for (bool roll : {false, true}) {
        phys::World world;
        phys::Aircraft heli(world, gen::Craft::Heli, land, {0, 1000, 0}, 0.0f);
        REQUIRE(run(world, heli, {.throttle = .45f, .piloted = true}, 4.0f));
        const phys::FlightInput input{.pitch = roll ? 0.0f : 1.0f, .roll = roll ? 1.0f : 0.0f,
                                      .aerobatic = true, .piloted = true};
        float lowest = 1.0f;
        bool recovered = false;
        for (int i = 0; i < 60 && !recovered; ++i) {
            REQUIRE(run(world, heli, input, .1f));
            const float up = heli.body(1.0f)[1].y;
            lowest = std::min(lowest, up);
            recovered = lowest < -.95f && up > .95f;
        }
        CHECK(recovered);
    }
}

TEST_CASE("releasing either rudder preserves the direction of yaw initially") {
    const auto& land = plan42().island();
    for (const float speed : {80.0f, 260.0f}) {
        for (const float rudder : {-1.0f, 1.0f}) {
            CAPTURE(speed);
            CAPTURE(rudder);
            phys::World world;
            phys::Aircraft plane(world, gen::Craft::Jet, land, {0, 2000, 0}, 0.0f);
            for (float v = 10.0f; v <= speed; v += 10.0f) {
                world.bodies().SetLinearVelocity(plane.id(), JPH::Vec3(0, 0, v));
                world.step();
                plane.afterStep();
                REQUIRE_FALSE(plane.crashed());
            }
            REQUIRE(run(world, plane, {.rudder = rudder, .piloted = true}, .5f));
            const auto prior = plane.forward();
            const auto angle = [](glm::vec3 f) { return std::atan2(f.x, f.z); };
            CHECK(angle(prior) * rudder < 0.0f);
            REQUIRE(run(world, plane, {.piloted = true}, .08f));
            CHECK((angle(plane.forward()) - angle(prior)) * rudder < 0.0f);
        }
    }
}
