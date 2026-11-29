#include "cars.hpp"
#include "vehicle.hpp"

#include <doctest.h>

#include <array>
#include <cmath>

namespace {

// Flat 400 x 400 m floor at y = 0 round the origin (cells -1..0).
void floor(phys::World& w) {
    for (int cx : {-1, 0})
        for (int cz : {-1, 0}) {
            gen::CellColliders c;
            c.cell = {cx, cz};
            c.triangles = {{0, 0, 0}, {0, 0, 256}, {256, 0, 0}, {256, 0, 0}, {0, 0, 256}, {256, 0, 256}};
            w.addStatic(c);
        }
}

void run(phys::World& w, phys::Vehicle& v, const phys::DriveInput& in, float seconds) {
    for (int i = 0; i < int(seconds / phys::World::kStep); ++i) {
        v.drive(in, phys::World::kStep);
        w.step();
        v.afterStep();
    }
}

}  // namespace

TEST_CASE("vehicle: settles on its wheels, drives, steers, brakes") {
    phys::World w;
    floor(w);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, 0.0f}, 0.0f);
    run(w, car, {}, 2.0f);
    MESSAGE("settled at y " << car.position().y);
    CHECK(car.position().y == doctest::Approx(0.0f).epsilon(0.1));  // standing, not sunk or high
    CHECK(std::abs(car.position().y) < 0.12f);
    const glm::mat4 b = car.body(1.0f);
    CHECK(glm::vec3(b[1]).y > 0.99f);  // upright

    // Wheels sit where the mesh has them.
    const auto wheels = car.wheels();
    const gen::CarSpec s = car.spec();
    CHECK(wheels[0][3].x == doctest::Approx(s.track).epsilon(0.05));
    CHECK(wheels[0][3].z == doctest::Approx(s.wheelbase * 0.5f).epsilon(0.05));
    CHECK(std::abs(wheels[0][3].y - s.wheelR) < 0.1f);

    run(w, car, {1.0f, 0.0f, false}, 4.0f);
    CHECK(car.forwardSpeed() > 8.0f);
    CHECK(car.position().z > 10.0f);
    CHECK(std::abs(car.position().x) < 1.0f);  // straight

    // Right is the driver's right: facing +z that is -x; the heading turns clockwise (+).
    const float before = car.heading();
    run(w, car, {0.5f, 1.0f, false}, 1.5f);
    CHECK(car.position().x < -1.0f);
    CHECK(std::remainder(car.heading() - before, 6.2831853f) > 0.3f);

    run(w, car, {-1.0f, 0.0f, false}, 4.0f);  // brakes, then reverses
    CHECK(car.forwardSpeed() < 0.5f);
    CHECK(glm::vec3(car.body(1.0f)[1]).y > 0.9f);  // still upright
}

TEST_CASE("cars: get in a parked car, drive it into another, get out") {
    phys::World w;
    floor(w);
    Cars cars(w);
    gen::CellColliders cell;
    cell.cell = {0, 0};
    gen::Plant a{gen::Model::Sedan, {20.0f, 0.0f, 20.0f}, 0.0f, 1.0f, {0.8f, 0.1f, 0.1f}};
    gen::Plant b{gen::Model::Coupe, {20.0f, 0.0f, 45.0f}, 0.0f, 1.0f, {0.1f, 0.1f, 0.8f}};
    cell.cars = {a, b};
    cars.addCell(cell);
    for (int i = 0; i < 60; ++i) w.step();
    cars.update({0, 0, 0});
    CHECK(cars.hidden().empty());  // parked cars sleep where they stand

    CHECK_FALSE(cars.enter({30.0f, 0.0f, 20.0f}));  // too far from its side
    REQUIRE(cars.enter({21.5f, 0.0f, 20.0f}));
    REQUIRE(cars.hidden().size() == 1);
    CHECK(cars.hidden()[0].x == doctest::Approx(20.0));
    CHECK(cars.hidden()[0].z == doctest::Approx(20.0));

    std::vector<VehicleDraw> draws;
    cars.draws(1.0f, draws);
    REQUIRE(draws.size() == 1);
    const gen::CarSpec s = gen::carSpec(gen::Model::Sedan);
    CHECK(draws[0].joints[1][3].y == doctest::Approx(s.wheelR).epsilon(0.15));
    CHECK(draws[0].joints[1][3].x == doctest::Approx(s.track).epsilon(0.05));

    const std::uint64_t id = cars.drivenId();
    CHECK(id != Cars::kNone);
    CHECK(cars.damage(id) == 0.0f);
    for (int i = 0; i < 6 * 60; ++i) {  // full throttle into the hatchback
        cars.drive({1.0f, 0.0f, false}, phys::World::kStep);
        w.step();
        cars.afterStep();
        cars.hurt(w.takeCrashes(), phys::World::kStep);
        cars.update(cars.driven()->position());
    }
    // A knock, not a wreck; a few more like it wreck the car.
    const float knocked = cars.damage(id);
    MESSAGE("damage after the crash ", knocked);
    CHECK(knocked > 0.05f);
    CHECK(knocked < 0.6f);
    const phys::Crash hard{cars.driven()->id(), JPH::BodyID(), {1.0f, 0.0f, 0.0f}, 25.0f};
    std::vector<fx::Source> fires;
    cars.fires(fires);
    CHECK(fires.empty());  // knocks do not smoke
    cars.hurt({hard, hard}, phys::World::kStep);
    CHECK(cars.damage(id) == 1.0f);
    CHECK(cars.smoking(id) < 0.0f);  // 25 m/s: wrecked, not smoking
    const phys::Crash harder{cars.driven()->id(), JPH::BodyID(), {1.0f, 0.0f, 0.0f}, 35.0f};
    cars.hurt({harder}, phys::World::kStep);
    CHECK(cars.smoking(id) >= 0.0f);
    cars.fires(fires);
    REQUIRE(fires.size() == 1);
    CHECK(fires[0].smoke > 0.3f);
    CHECK(fires[0].fire == 0.0f);
    for (int i = 0; i < 10 * 60; ++i) cars.hurt({}, phys::World::kStep);
    fires.clear();
    cars.fires(fires);
    REQUIRE(fires.size() == 1);
    CHECK(fires[0].smoke == 1.0f);
    CHECK(fires[0].fire > 0.9f);  // burning kFireAfter later
    CHECK(cars.damage(id + 1) == 1.0f);  // no such car
    CHECK(cars.hidden().size() == 2);  // the hatchback woke and is drawn from its body
    draws.clear();
    cars.draws(1.0f, draws);
    CHECK(draws.size() == 2);

    const glm::vec3 car = cars.driven()->position(), out = cars.leave();
    CHECK_FALSE(cars.driving());
    CHECK(glm::distance(glm::vec2(out.x, out.z), glm::vec2(car.x, car.z)) > s.half.x);
    CHECK(out.y == doctest::Approx(0.05f).epsilon(0.1));

    cars.dropCell({0, 0});  // the knocked car goes back to its slot; the driven one stays
    CHECK(cars.hidden().size() == 1);

    // Back in the burning car: it blows up with the driver in it.
    REQUIRE(cars.enter(out));
    CHECK(cars.takeBlasts().empty());
    const glm::vec3 before = cars.driven()->velocity();
    for (int i = 0; i < 6 * 60; ++i) cars.hurt({}, phys::World::kStep);  // past kFireAfter + kBurnTime
    const std::vector<Cars::Blast> blasts = cars.takeBlasts();
    REQUIRE(blasts.size() == 1);  // once
    CHECK(blasts[0].id == id);
    CHECK(blasts[0].driven);
    CHECK(!cars.driving());  // the driver is out
    CHECK(glm::distance(blasts[0].out, blasts[0].at) < 4.0f);
    w.step();
    const phys::Vehicle* shell = nullptr;
    std::vector<phys::Vehicle*> all;
    cars.vehicles(all);
    for (const phys::Vehicle* v : all)
        if (glm::distance(v->position(), blasts[0].at) < 2.0f) shell = v;
    REQUIRE(shell != nullptr);
    CHECK(shell->velocity().y > before.y + 5.0f);  // thrown up
    CHECK(!cars.enter(blasts[0].out));  // a shell cannot be got into
    std::vector<VehicleDraw> shells;
    cars.draws(1.0f, shells);
    CHECK(std::count_if(shells.begin(), shells.end(), [](const VehicleDraw& d) { return d.burnt; }) == 1);
    fires.clear();
    cars.fires(fires);
    REQUIRE(fires.size() == 1);
    CHECK(fires[0].fire < 0.7f);  // dying down
}

TEST_CASE("vehicle: quick off the line; at speed full lock runs wide (the front saturates), no drift") {
    phys::World w;
    floor(w);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -150.0f}, 0.0f);
    run(w, car, {}, 1.0f);
    float t = 0.0f;
    while (car.forwardSpeed() < 20.0f && t < 15.0f) run(w, car, {1.0f, 0.0f, false}, 0.1f), t += 0.1f;
    MESSAGE("0-72 km/h in " << t << " s");
    CHECK(t < 4.5f);
    // Full lock at speed for a second and a half: the turning radius and how far the velocity
    // points away from the nose (drift).
    float yawRate = 0.0f, slip = 0.0f;
    for (int i = 0; i < 15; ++i) {
        const float h0 = car.heading();
        run(w, car, {0.15f, 1.0f, false}, 0.1f);
        yawRate = std::remainder(car.heading() - h0, 6.2831853f) / 0.1f;
        const glm::vec3 v = car.velocity(), f = glm::vec3(car.body(1.0f)[2]);
        slip = std::max(slip, std::acos(std::clamp(glm::dot(glm::normalize(glm::vec2(v.x, v.z)),
                                                            glm::normalize(glm::vec2(f.x, f.z))), -1.0f, 1.0f)));
    }
    const float speed = glm::length(car.velocity()), radius = speed / std::max(std::abs(yawRate), 1e-3f);
    MESSAGE("at " << speed << " m/s: radius " << radius << " m, slip " << slip * 57.3f << " deg");
    CHECK(speed > 14.0f);
    CHECK(radius > 35.0f);  // about 1 g of grip, less at the front: understeer
    CHECK(radius < 60.0f);
    CHECK(slip < 0.1f);  // no drift
}

TEST_CASE("vehicle: at highway speed a steering key turns slightly, then faster, full after half a second") {
    CHECK(phys::keyGain(19.0f, 0.0f) == doctest::Approx(1.0f));  // under 70 km/h: full
    CHECK(phys::keyGain(25.0f, 0.0f) == doctest::Approx(phys::kLightSteer));
    CHECK(phys::keyGain(25.0f, 0.1f) == doctest::Approx(phys::kLightSteer));
    const float g2 = phys::keyGain(25.0f, 0.2f), g3 = phys::keyGain(25.0f, 0.3f), g4 = phys::keyGain(25.0f, 0.4f);
    CHECK(g2 > phys::kLightSteer);
    CHECK(g3 - g2 > g2 - phys::kLightSteer);  // faster and faster
    CHECK(g4 - g3 > g3 - g2);
    CHECK(phys::keyGain(25.0f, 0.5f) == doctest::Approx(1.0f));
    // A 0.3 s tap at 25 m/s: the keyboard's turns far less than the same analogue input; a
    // held key soon turns as hard.
    const auto turn = [](bool keys, float seconds) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -190.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (float t = 0.0f; car.forwardSpeed() < 25.0f && t < 20.0f; t += 0.1f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
        const float h0 = car.heading();
        run(w, car, {0.3f, 1.0f, false, keys}, seconds);
        run(w, car, {0.3f, 0.0f, false, keys}, 1.0f);
        return std::abs(std::remainder(car.heading() - h0, 6.2831853f));
    };
    const float tapKeys = turn(true, 0.3f), tap = turn(false, 0.3f), heldKeys = turn(true, 1.2f), held = turn(false, 1.2f);
    MESSAGE("tap: keys " << tapKeys << " rad, analogue " << tap << "; held 1.2 s: keys " << heldKeys << ", analogue " << held);
    CHECK(tapKeys < 0.45f * tap);
    CHECK(heldKeys > 0.6f * held);
}

TEST_CASE("vehicle: stays on four wheels in a full-lock turn at speed and over a bump") {
    for (const gen::Model m : {gen::Model::Sedan, gen::Model::Coupe, gen::Model::Suv, gen::Model::Van, gen::Model::BoxVan}) {
        phys::World w;
        floor(w);
        gen::CellColliders bump;  // a 0.2 m hump across the road, 2 m long, at z = 40
        bump.cell = {0, 0};
        for (float x0 : {-40.0f, 0.0f})
            for (const auto [za, zb, ya, yb] : {std::array{39.0f, 40.0f, 0.0f, 0.2f}, std::array{40.0f, 41.0f, 0.2f, 0.0f}})
                bump.triangles.insert(bump.triangles.end(), {{x0, ya, za}, {x0, yb, zb}, {x0 + 40, ya, za},
                                                             {x0 + 40, ya, za}, {x0, yb, zb}, {x0 + 40, yb, zb}});
        w.addStatic(bump);
        phys::Vehicle car(w, gen::carSpec(m), {0.0f, 0.3f, -150.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (float t = 0.0f; car.position().z < 30.0f && t < 20.0f; t += 0.05f) run(w, car, {1.0f, 0.0f, false}, 0.05f);
        const float bumpSpeed = car.forwardSpeed();
        float air = 0.0f, lift = 0.0f;  // over the bump: time with no wheel down, peak height
        for (float t = 0.0f; car.position().z < 70.0f && t < 5.0f; t += phys::World::kStep) {
            run(w, car, {1.0f, 0.0f, false}, phys::World::kStep);
            if (car.wheelsOnGround() == 0) air += phys::World::kStep;
            lift = std::max(lift, car.position().y);
        }
        float tilt = 0.0f, light = 0.0f;  // full lock: peak roll, time with a wheel up
        for (int i = 0; i < int(2.0f / phys::World::kStep); ++i) {
            run(w, car, {0.3f, 1.0f, false}, phys::World::kStep);
            tilt = std::max(tilt, std::acos(std::clamp(glm::vec3(car.body(1.0f)[1]).y, -1.0f, 1.0f)));
            if (car.wheelsOnGround() < 4) light += phys::World::kStep;
        }
        // The same from the keys at highway speed, held: the lock opens to the full range (keyLimit).
        phys::World w2;
        floor(w2);
        phys::Vehicle keyed(w2, gen::carSpec(m), {0.0f, 0.3f, -190.0f}, 0.0f);
        run(w2, keyed, {}, 1.0f);
        for (float t = 0.0f; keyed.forwardSpeed() < 42.0f && t < 20.0f; t += 0.05f) run(w2, keyed, {1.0f, 0.0f, false}, 0.05f);
        float keyTilt = 0.0f, keyLight = 0.0f;  // a slalom: right a second, left a second, right again
        for (int i = 0; i < int(3.0f / phys::World::kStep); ++i) {
            run(w2, keyed, {0.3f, (i * phys::World::kStep < 1.0f || i * phys::World::kStep >= 2.0f) ? 1.0f : -1.0f, false, true}, phys::World::kStep);
            keyTilt = std::max(keyTilt, std::acos(std::clamp(glm::vec3(keyed.body(1.0f)[1]).y, -1.0f, 1.0f)));
            if (keyed.wheelsOnGround() < 4) keyLight += phys::World::kStep;
        }
        MESSAGE("model " << int(m) << ": bump at " << bumpSpeed << " m/s air " << air << " s peak y " << lift
                         << "; turn roll " << tilt * 57.3f << " deg, wheel up " << light << " s; keys roll "
                         << keyTilt * 57.3f << " deg, wheel up " << keyLight << " s");
        CHECK(keyTilt < 0.15f);
        CHECK(keyLight < 0.1f);
        CHECK(bumpSpeed > 30.0f);
        CHECK(air < 0.45f);   // a hop, not a flight
        CHECK(lift < (m == gen::Model::BoxVan ? 0.85f : 0.8f));  // the box van: tall and heavy
        CHECK(tilt < 0.15f);  // was 60 deg on two wheels, held up by the roll limiter
        CHECK(light < 0.1f);
    }
}

TEST_CASE("vehicle: every model gets going quickly") {
    for (const gen::Model m : {gen::Model::Sedan, gen::Model::Coupe, gen::Model::Suv, gen::Model::Van, gen::Model::BoxVan}) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(m), {0.0f, 0.3f, -150.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        float t = 0.0f;
        while (car.forwardSpeed() < 15.0f && t < 15.0f) run(w, car, {1.0f, 0.0f, false}, 0.1f), t += 0.1f;
        MESSAGE("model " << int(m) << ": 0-54 km/h in " << t << " s");
        CHECK(t < 3.5f);
    }
}

TEST_CASE("vehicle: the handbrake swings the tail out; long hard braking locks the wheels") {
    const auto turn = [](bool handbrake) {  // heading change over 1 s of full lock from 16 m/s
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -150.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        while (car.forwardSpeed() < 16.0f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
        const float h0 = car.heading();
        run(w, car, {0.0f, 1.0f, handbrake}, 1.0f);
        if (handbrake) CHECK(car.grip(2) < 0.2f);
        CHECK(car.grip(0) > 0.9f);  // a little understeer at 16 m/s
        return std::abs(std::remainder(car.heading() - h0, 6.2831853f));
    };
    const float plain = turn(false), swung = turn(true);
    MESSAGE("turned " << plain * 57.3f << " deg, with the handbrake " << swung * 57.3f << " deg");
    CHECK(swung > plain * 1.3f);

    phys::World w;
    floor(w);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -150.0f}, 0.0f);
    run(w, car, {}, 1.0f);
    while (car.forwardSpeed() < 20.0f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
    w.bodies().SetLinearVelocity(car.id(), phys::toJolt(glm::vec3(car.body(1.0f)[2]) * 55.0f));  // 200 km/h
    run(w, car, {-1.0f, 0.0f, false}, 1.0f);
    const float unlocked = car.grip(0);  // not locked yet: only speed's understeer
    CHECK(unlocked > 0.6f);
    run(w, car, {-1.0f, 0.0f, false}, phys::Vehicle::kLockAfter);
    MESSAGE("braking 3 s from 55 m/s: " << car.forwardSpeed() << " m/s, grip front " << car.grip(0) << " rear " << car.grip(2));
    REQUIRE(car.forwardSpeed() > 3.0f);
    CHECK(car.grip(0) < 0.9f);  // locking: less grip, the front most
    CHECK(car.grip(0) <= car.grip(2));
    const float locked = car.grip(0);
    run(w, car, {0.0f, 0.0f, false}, 0.1f);
    CHECK(car.grip(0) > locked + 0.25f);  // let go: grip again
}

TEST_CASE("vehicle: a kerb struck sideways at speed rolls it over; slower it tips back") {
    const auto slide = [](float speed, int& trips) {  // sliding +x into a 0.15 m kerb at x = 4
        phys::World w;
        floor(w);
        gen::CellColliders kerb;
        kerb.cell = {0, 0};
        const float h = 0.15f;
        kerb.triangles = {{4, 0, 0}, {4, h, 0}, {4, 0, 100}, {4, 0, 100}, {4, h, 0}, {4, h, 100},       // its face
                          {4, h, 0}, {60, h, 0}, {4, h, 100}, {4, h, 100}, {60, h, 0}, {60, h, 100}};  // its top
        w.addStatic(kerb);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, 50.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        w.bodies().SetLinearVelocity(car.id(), JPH::Vec3(speed, 0.0f, 0.0f));
        run(w, car, {}, 4.0f);
        trips = car.trips();
        return glm::vec3(car.body(1.0f)[1]).y;  // up: 1 on its wheels, < 0 on its roof
    };
    int fastTrips = 0, slowTrips = 0;
    const float fast = slide(14.0f, fastTrips), slow = slide(12.5f, slowTrips);
    MESSAGE("up after a kerb at 14 m/s " << fast << " (trips " << fastTrips << "), at 12.5 m/s " << slow << " (trips " << slowTrips << ")");
    CHECK(fastTrips >= 1);
    CHECK(fast < 0.3f);  // over on its side or roof
    CHECK(slowTrips >= 1);
    CHECK(slow > 0.95f);  // slower at the kerb (sliding tyres grip): it tips, then drops back
}

TEST_CASE("vehicle: landing sideways skids instead of tripping; I flips an upset car back") {
    phys::World w;
    floor(w);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 2.5f, 50.0f}, 0.0f);
    // Dropped from 2 m while moving 14 m/s sideways (a jump turned 90 degrees).
    w.bodies().SetLinearVelocity(car.id(), JPH::Vec3(14.0f, 0.0f, 0.0f));
    run(w, car, {}, 3.0f);
    MESSAGE("landed sideways at 14 m/s: up " << glm::vec3(car.body(1.0f)[1]).y << ", trips " << car.trips());
    CHECK(car.trips() == 0);
    CHECK(glm::vec3(car.body(1.0f)[1]).y > 0.95f);
    CHECK_FALSE(car.flip());  // on its wheels: nothing to do

    // On its roof, still: one push and it lands on its wheels.
    phys::Vehicle upset(w, gen::carSpec(gen::Model::Sedan), {20.0f, 2.0f, 0.0f}, 0.0f);
    w.bodies().SetRotation(upset.id(), JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), 3.0f), JPH::EActivation::Activate);
    run(w, upset, {}, 3.0f);
    REQUIRE(glm::vec3(upset.body(1.0f)[1]).y < phys::Vehicle::kUpset);
    CHECK(upset.flip());
    run(w, upset, {}, 3.0f);
    MESSAGE("flipped: up " << glm::vec3(upset.body(1.0f)[1]).y);
    CHECK(glm::vec3(upset.body(1.0f)[1]).y > 0.95f);
}

TEST_CASE("vehicle: in town (40-60 km/h) full lock from the keys turns tightly, and the steering answers quickly") {
    // Steady full lock from the keys at a held speed: the radius of the turn.
    const auto radius = [](float target) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -150.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (float t = 0.0f; car.forwardSpeed() < target && t < 15.0f; t += 0.1f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
        float rate = 0.0f, reach = 0.0f;
        for (int i = 0; i < 20; ++i) {
            const float h0 = car.heading();
            const float throttle = std::clamp((target - car.forwardSpeed()) * 0.5f + 0.2f, 0.0f, 1.0f);
            run(w, car, {throttle, 1.0f, false, true}, 0.05f);
            rate = std::remainder(car.heading() - h0, 6.2831853f) / 0.05f;
            if (reach == 0.0f && std::abs(rate) * glm::length(car.velocity()) > 5.0f) reach = 0.05f * float(i + 1);
        }
        const float speed = glm::length(car.velocity());
        MESSAGE("at " << speed * 3.6f << " km/h: radius " << speed / std::max(std::abs(rate), 1e-3f) << " m, 0.5 g after " << reach << " s");
        return speed / std::max(std::abs(rate), 1e-3f);
    };
    const float r40 = radius(11.0f), r58 = radius(16.0f);
    // Held a second, so the lock has opened to the full range (keyLimit): the front slides past
    // its peak and pushes a little wider than the narrowed lock did (17 m and 31 m).
    CHECK(r40 < 25.0f);
    CHECK(r58 < 44.0f);
}

TEST_CASE("vehicle: the keys' lock narrows with speed, then opens to the full range after half a second held") {
    const float narrow = phys::keyLimit(25.0f, 0.0f);
    CHECK(narrow < 0.2f);                                              // about 6.6 deg at 90 km/h
    CHECK(phys::keyLimit(25.0f, 0.3f) == doctest::Approx(narrow));     // the curve kept
    CHECK(phys::keyLimit(25.0f, phys::kLightHold) == doctest::Approx(narrow));
    const float mid = phys::keyLimit(25.0f, phys::kLightHold + phys::kOpenTime * 0.5f);
    CHECK(mid > narrow);
    CHECK(mid < 1.0f);
    CHECK(phys::keyLimit(25.0f, phys::kLightHold + phys::kOpenTime) == doctest::Approx(1.0f));  // full range
    CHECK(phys::keyLimit(0.0f, 0.0f) == doctest::Approx(1.0f));

    // Held a second at 90 km/h: it turns much harder in the second half than the narrowed lock did.
    phys::World w;
    floor(w);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -190.0f}, 0.0f);
    run(w, car, {}, 1.0f);
    for (float t = 0.0f; car.forwardSpeed() < 25.0f && t < 20.0f; t += 0.1f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
    const float h0 = car.heading();
    run(w, car, {0.3f, 1.0f, false, true}, 0.5f);
    const float h1 = car.heading();
    run(w, car, {0.3f, 1.0f, false, true}, 0.5f);
    const float first = std::abs(std::remainder(h1 - h0, 6.2831853f)), second = std::abs(std::remainder(car.heading() - h1, 6.2831853f));
    MESSAGE("heading change: " << first << " rad in the first half second, " << second << " in the second");
    CHECK(second > 2.0f * first);
}

TEST_CASE("vehicle: at highway speed a key pressed the other way within half a second steers fully") {
    const auto counter = [](float gap) {  // right for 0.6 s, `gap` s of nothing, then left 0.15 s
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -190.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (float t = 0.0f; car.forwardSpeed() < 25.0f && t < 20.0f; t += 0.1f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
        run(w, car, {0.3f, 1.0f, false, true}, 0.6f);
        run(w, car, {0.3f, 0.0f, false, true}, gap);
        const float h0 = car.heading();
        run(w, car, {0.3f, -1.0f, false, true}, 0.15f);
        run(w, car, {0.3f, 0.0f, false, true}, 0.3f);
        return std::remainder(car.heading() - h0, 6.2831853f);
    };
    const float quick = counter(0.1f), late = counter(1.5f);
    MESSAGE("counter-steer after 0.1 s: " << quick << " rad, after 1.5 s: " << late);
    CHECK(std::abs(quick) > 2.0f * std::abs(late));
}
