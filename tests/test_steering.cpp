#include "vehicle_test.hpp"
#include "steering_scenarios.hpp"
#include <doctest.h>
#include <cmath>
using vehicle_test::floor;
using vehicle_test::run;

TEST_CASE("keyboard steering keeps short taps small at measured travel distances") {
    for (float speed : {40 / 3.6f, 100 / 3.6f, 140 / 3.6f})
        for (int pulse : {1, 3, 5, 6})
            for (float side : {-1.0f, 1.0f}) {
                const auto r = steering_test::gesture(speed, pulse, speed < 15 ? 10 : 30, side);
                CAPTURE(speed);
                CAPTURE(pulse);
                CAPTURE(side);
                CAPTURE(r.lateral);
                const float offset = -side * r.lateral;
                CHECK(offset > .003f);
                CHECK(offset < .20f);
                if (pulse == 5) CHECK(offset > .06f);
                CHECK(r.maximumSteer < .1f);
                CHECK(r.finalSteer == doctest::Approx(0));
                CHECK(r.up > .98f);
            }
}

TEST_CASE("keyboard holds provide substantial direction change with speed-sensitive physical lock") {
    for (float speed : {40 / 3.6f, 100 / 3.6f, 140 / 3.6f})
        for (int pulse : {9, 12, 15, 24})
            for (float side : {-1.0f, 1.0f}) {
                const auto r = steering_test::gesture(speed, pulse, speed < 15 ? 10 : 30, side);
                CAPTURE(speed);
                CAPTURE(pulse);
                CAPTURE(side);
                CAPTURE(r.lateral);
                CHECK(-side * r.lateral > (pulse == 9 ? .2f : pulse == 12 ? .4f : .65f));
                CHECK(-side * r.travelAngle > (pulse == 9 ? .01f : .025f));
                CHECK(side * r.heading > .01f);
                if (pulse == 24) {
                    CHECK(r.maximumSteer < .65f);
                    CHECK(r.wheelAngle == doctest::Approx(r.maximumSteer * phys::Vehicle::kMaxSteer).epsilon(.02));
                }
                CHECK(r.speed > speed * .65f);
                CHECK(r.up > .97f);
            }
}

TEST_CASE("precision and sustained steering remain usable across car classes") {
    for (auto model :
         {gen::Model::Coupe, gen::Model::Suv, gen::Model::Van, gen::Model::BoxVan, gen::Model::Taxi}) {
        const auto tap = steering_test::gesture(100 / 3.6f, 5, 30, 1, model);
        const auto hold = steering_test::gesture(100 / 3.6f, 24, 30, 1, model);
        CAPTURE(model);
        CAPTURE(tap.lateral);
        CAPTURE(hold.lateral);
        CHECK(-tap.lateral > .02f);
        CHECK(-tap.lateral < .2f);
        CHECK(-hold.lateral > 1.0f);
        CHECK(hold.maximumSteer < .3f);
        CHECK(hold.wheelAngle == doctest::Approx(hold.maximumSteer * phys::Vehicle::kMaxSteer).epsilon(.02));
        CHECK(hold.up > .95f);
    }
}

TEST_CASE("committed direct countersteer crosses neutral without a precision pause") {
    phys::KeyboardSteering control;
    float steer = 0;
    for (int i = 0; i < 24; ++i)
        steer = control.update(1, 40, 2.8f, .6f, phys::World::kStep, steer);
    REQUIRE(steer == doctest::Approx(1));
    for (int tick = 1; tick <= 12; ++tick) {
        const float previous = steer;
        steer = control.update(-1, 40, 2.8f, .6f, phys::World::kStep, steer);
        CHECK(steer < previous - .1f);
        if (tick == 7) CHECK(steer < -.1f);
    }
    CHECK(steer == doctest::Approx(-1));
}

TEST_CASE("released steering rearms precision and weak alternating taps never commit") {
    phys::KeyboardSteering control;
    float steer = 0;
    for (int i = 0; i < 24; ++i)
        steer = control.update(1, 40, 2.8f, .6f, phys::World::kStep, steer);
    for (int i = 0; i < 12; ++i)
        steer = control.update(0, 40, 2.8f, .6f, phys::World::kStep, steer);
    CHECK(steer == doctest::Approx(0));
    for (int repeat = 0; repeat < 6; ++repeat) {
        const float side = repeat % 2 ? -1.f : 1.f;
        for (int i = 0; i < 5; ++i)
            steer = control.update(side, 40, 2.8f, .6f, phys::World::kStep, steer);
        CHECK(std::abs(steer) < .02f);
    }
}

TEST_CASE("a brief neutral gap retains recovery authority but 200ms rearms road taps") {
    for (int gap : {2, 12}) {
        phys::KeyboardSteering control;
        float steer = 0;
        for (int i = 0; i < 24; ++i)
            steer = control.update(1, 40, 2.8f, .6f, phys::World::kStep, steer);
        for (int i = 0; i < gap; ++i)
            steer = control.update(0, 40, 2.8f, .6f, phys::World::kStep, steer);
        for (int i = 0; i < 5; ++i)
            steer = control.update(-1, 40, 2.8f, .6f, phys::World::kStep, steer);
        CAPTURE(gap);
        if (gap == 2)
            CHECK(steer < -.3f);
        else
            CHECK(steer > -.02f);
    }
}

TEST_CASE("physical countersteering can reverse yaw after a highway swerve") {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan), {0, .3f, 0}, 0);
    steering_test::accelerate(world, car, 100 / 3.6f);
    for (int i = 0; i < 15; ++i)
        steering_test::step(world, car, {.throttle = .3f, .steer = 1, .keys = true});
    const float h0 = car.heading();
    for (int i = 0; i < 6; ++i)
        steering_test::step(world, car, {.throttle = .3f, .steer = 1, .keys = true});
    REQUIRE(std::remainder(car.heading() - h0, 6.2831853f) > 0);
    for (int i = 0; i < 24; ++i)
        steering_test::step(world, car, {.throttle = .3f, .steer = -1, .keys = true});
    const float before = car.heading();
    for (int i = 0; i < 6; ++i)
        steering_test::step(world, car, {.throttle = .3f, .steer = -1, .keys = true});
    MESSAGE("countersteer yaw change=" << std::remainder(car.heading() - before, 6.2831853f));
    CHECK(car.steering() < -.05f);
    CHECK(std::remainder(car.heading() - before, 6.2831853f) < -.005f);
    CHECK(car.body(1)[1].y > .97f);
}

TEST_CASE("fixed-step car control gives the same quantized gesture across render rates") {
    const auto schedule = [](int hz) {
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan), {0, .3f, 0}, 0);
        steering_test::accelerate(world, car, 100 / 3.6f);
        const auto start = car.position();
        int tick = 0;
        for (int frame = 0; frame < hz; ++frame) {
            const int steps = world.due(1.0f / hz);
            for (int i = 0; i < steps; ++i, ++tick)
                steering_test::step(world, car, {.throttle = .3f, .steer = tick < 5 ? 1.0f : 0.0f, .keys = true});
        }
        CHECK(tick >= 59);
        CHECK(tick <= 60);
        return glm::vec2(car.position().x - start.x, car.steering());
    };
    const auto baseline = schedule(60);
    for (int hz : {30, 144}) {
        const auto result = schedule(hz);
        CAPTURE(hz);
        CHECK(result.x == doctest::Approx(baseline.x).epsilon(.04).scale(.01));
        CHECK(result.y == doctest::Approx(0));
    }
}

TEST_CASE("vehicle: the service brakes can stop every body type from 100 km/h") {
    for (const auto model :
         {gen::Model::Sedan, gen::Model::Coupe, gen::Model::Suv, gen::Model::Van, gen::Model::BoxVan}) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(model), {0.0f, .3f, -190.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        constexpr float brakeSpeed = 100.0f / 3.6f;
        constexpr int accelerationSteps = int(20.0f / phys::World::kStep);
        // Apply the brakes at the first physics tick at or above the target speed.
        for (int i = 0; i < accelerationSteps && car.forwardSpeed() < brakeSpeed; ++i)
            run(w, car, {1.0f}, phys::World::kStep);
        REQUIRE(car.forwardSpeed() >= brakeSpeed);
        const float start = car.position().z;
        for (int i = 0; i < 240 && car.forwardSpeed() > .5f; ++i)
            run(w, car, {.brake = true}, phys::World::kStep);
        MESSAGE("model " << int(model) << " stopped in " << car.position().z - start << " m");
        CHECK(car.forwardSpeed() <= .5f);
        CHECK(car.position().z - start < 42.0f);
    }
}

TEST_CASE(
    "vehicle: in town (40-60 km/h) full lock from the keys turns tightly, and the steering answers quickly") {

    const auto radius = [](float target) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -150.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (float t = 0.0f; car.forwardSpeed() < target && t < 15.0f; t += 0.1f)
            run(w, car, {1.0f, 0.0f, false}, 0.1f);
        float rate = 0.0f, reach = 0.0f;
        for (int i = 0; i < 20; ++i) {
            const float h0 = car.heading();
            const float throttle = std::clamp((target - car.forwardSpeed()) * 0.5f + 0.2f, 0.0f, 1.0f);
            run(w, car, {throttle, 1.0f, false, true}, 0.05f);
            rate = std::remainder(car.heading() - h0, 6.2831853f) / 0.05f;
            if (reach == 0.0f && std::abs(rate) * glm::length(car.velocity()) > 5.0f) reach = 0.05f * float(i + 1);
        }
        const float speed = glm::length(car.velocity());
        MESSAGE("at " << speed * 3.6f << " km/h: radius " << speed / std::max(std::abs(rate), 1e-3f)
                      << " m, 0.5 g after " << reach << " s");
        return speed / std::max(std::abs(rate), 1e-3f);
    };
    const float r40 = radius(11.0f), r58 = radius(16.0f);
    CHECK(r40 < 25.0f);
    CHECK(r58 < 44.0f);
}

TEST_CASE("sustained steering changes travel direction during the first quarter second") {
    for (float speed : {40 / 3.6f, 100 / 3.6f, 140 / 3.6f}) {
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan), {0, .3f, 0}, 0);
        steering_test::accelerate(world, car, speed);
        const float h0 = car.heading();
        const auto frame = car.body(1);
        const auto right = glm::normalize(glm::vec3(frame[0])), forward = glm::normalize(glm::vec3(frame[2]));
        for (int tick = 1; tick <= 18; ++tick) {
            steering_test::step(world, car, {.throttle = .3f, .steer = 1, .keys = true});
            if (tick == 9 || tick == 12 || tick == 15 || tick == 18) {
                const auto v = car.velocity();
                const float heading = std::remainder(car.heading() - h0, 6.2831853f);
                const float travel = -std::atan2(glm::dot(v, right), glm::dot(v, forward));
                MESSAGE("at " << speed * 3.6f << "km/h after " << tick * 1000 / 60 << "ms heading=" << heading
                              << " travel=" << travel);
                const float minimum = tick == 9 ? .005f : tick == 12 ? .015f : tick == 15 ? .025f : .035f;
                CHECK(heading > minimum);
                CHECK(travel > minimum);
            }
        }
    }
}

TEST_CASE("a held key retains its gesture age across grass and asphalt") {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan), {0, .3f, 0}, 0);
    steering_test::accelerate(world, car, 100 / 3.6f);
    for (int i = 0; i < 24; ++i)
        steering_test::step(world, car, {.throttle = .3f, .steer = 1, .keys = true});
    REQUIRE(car.steering() > .05f);
    for (int i = 0; i < 6; ++i)
        steering_test::step(world, car, {.throttle = .3f, .steer = 1, .keys = true, .asphalt = false});
    for (int i = 0; i < 6; ++i)
        steering_test::step(world, car, {.throttle = .3f, .steer = 1, .keys = true});
    CHECK(car.steering() > .05f);
}

TEST_CASE("keyboard sustained authority has no forward or reverse speed ceiling") {
    for (float speed : {0.0f, -40.0f, 20.0f, 60.0f, 90.0f})
        for (float side : {-1.0f, 1.0f}) {
            phys::KeyboardSteering control;
            float steering = 0;
            for (int i = 0; i < 30; ++i)
                steering = control.update(side, speed, 2.8f, .6f, phys::World::kStep, steering);
            CHECK(steering == doctest::Approx(side));
        }
}

TEST_CASE("continuous traffic commands and grass retain their separate steering mapping") {
    for (bool keyboardGrass : {false, true}) {
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan), {0, .3f, 0}, 0);
        steering_test::accelerate(world, car, 100 / 3.6f);
        for (int i = 0; i < 24; ++i)
            steering_test::step(world, car,
                                {.throttle = .3f, .steer = 1, .keys = keyboardGrass, .asphalt = !keyboardGrass});
        CAPTURE(keyboardGrass);
        CHECK(car.steering() > 0);
        if (keyboardGrass)
            CHECK(car.steering() < .65f);
        else
            CHECK(car.steering() <= phys::roadSteeringLimit(car.forwardSpeed(), car.spec().wheelbase));
    }
}

TEST_CASE("a keyboard swerve near 70 km/h keeps grip before the aggressive unlock") {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan), {0, .3f, 0}, 0);
    steering_test::accelerate(world, car, 70.0f / 3.6f);
    const float heading = car.heading(), entrySpeed = car.forwardSpeed();
    for (int tick = 0; tick < 42; ++tick)
        steering_test::step(world, car, {.throttle = .3f, .steer = 1, .keys = true});
    const auto body = car.body(1);
    const float lateral = glm::dot(car.velocity(), glm::vec3(body[0]));
    CHECK(std::abs(lateral) < 1.1f);
    CHECK(car.forwardSpeed() > entrySpeed * .96f);
    CHECK(std::remainder(car.heading() - heading, 6.2831853f) > glm::radians(14.0f));
    CHECK(car.steering() * phys::Vehicle::kMaxSteer < glm::radians(8.0f));
}

TEST_CASE("the vehicle applies timed and brake authority on asphalt and unpaved ground") {
    for (const bool asphalt : {false, true}) {
        for (const int brake : {0, 1, 2}) {
            CAPTURE(asphalt);
            CAPTURE(brake);
            phys::World world;
            steering_test::runway(world);
            phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan), {0, .3f, 0}, 0);
            steering_test::accelerate(world, car, 125.0f / 3.6f);
            const int duration = brake == 0 ? 72 : 30;
            for (int tick = 1; tick <= duration; ++tick) {
                CAPTURE(tick);
                steering_test::step(world, car, {.throttle = brake == 1 && tick < 10 ? -1.0f : .3f,
                                                .steer = 1.0f, .handbrake = brake == 2 && tick < 10,
                                                .keys = true, .asphalt = asphalt});
                if (brake == 0 && tick <= 42) CHECK(car.steering() < .25f);
                if (brake != 0 && tick == 16) CHECK(car.steering() > .55f);
            }
            CHECK(car.steering() > .98f);
        }
    }
}

TEST_CASE("slow unpaved steering approaches full lock without a grip cap") {
    for (const float speed : {0.0f, 7.0f / 3.6f}) {
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan), {0, .3f, 0}, 0);
        steering_test::accelerate(world, car, speed);
        for (int tick = 0; tick < 30; ++tick)
            steering_test::step(world, car, {.steer = 1.0f, .keys = true, .asphalt = false});
        CHECK(car.steering() > .98f);
    }
}

TEST_CASE("steering authority preserves the hold boundary and expires after 42 idle ticks") {
    constexpr double dt = phys::World::kStep;
    phys::SteeringAuthority state;
    for (int tick = 1; tick <= 72; ++tick) {
        CAPTURE(tick);
        state = phys::steeringAuthority(state, 1, false, .2f, dt);
        if (tick <= 42) CHECK(state.limit == doctest::Approx(.2));
        if (tick == 43) CHECK(state.limit > .2f);
        if (tick == 48) CHECK(state.limit == doctest::Approx(.2832f));
        if (tick == 66) CHECK(state.limit == doctest::Approx(.9168f));
    }
    REQUIRE(state.limit == doctest::Approx(1));
    state = phys::steeringAuthority(state, -1, false, .2f, dt);
    REQUIRE(state.limit == doctest::Approx(1));
    for (int tick = 0; tick < 8; ++tick) state = phys::steeringAuthority(state, -1, false, .2f, dt);
    for (int tick = 1; tick <= 42; ++tick) {
        state = phys::steeringAuthority(state, tick % 5 == 0 ? -.3f : 0.0f, false, .2f, dt);
        CHECK(state.unlocked == (tick < 42));
    }
    REQUIRE(state.limit == doctest::Approx(.2));
    for (int tick = 0; tick < 41; ++tick) state = phys::steeringAuthority(state, 1, false, .2f, dt);
    state = phys::steeringAuthority(state, -1, false, .2f, dt);
    CHECK_FALSE(state.unlocked);
    CHECK(phys::steeringAuthority(state, -1, true, .2f, dt).limit == doctest::Approx(1));
}

TEST_CASE("grip estimation confirms trends, smooths changes, and holds through lost contact") {
    constexpr double dt = phys::World::kStep;
    auto grip = phys::estimateSteeringGrip({}, 0.0f, dt);
    CHECK_FALSE(grip.rollingAngle);
    grip = phys::estimateSteeringGrip(grip, 0.0f, dt);
    REQUIRE(grip.rollingAngle == 0.0f);
    const auto transient = phys::estimateSteeringGrip(grip, .12f, dt);
    CHECK(transient.rollingAngle == 0.0f);
    grip = phys::estimateSteeringGrip(transient, .12f, dt);
    REQUIRE(grip.rollingAngle);
    CHECK(*grip.rollingAngle > 0.0f);
    CHECK(*grip.rollingAngle < .12f);
    const float limit = phys::steeringGripLimit(grip, 1, .6f, .01f);
    CHECK(limit > phys::steeringGripLimit(grip, -1, .6f, .01f));
    CHECK(phys::steeringGripLimit(grip, -1, .6f, .01f) < phys::steeringGripLimit({0.0f}, -1, .6f, .01f));
    grip = phys::estimateSteeringGrip(grip, std::nullopt, dt);
    CHECK(phys::steeringGripLimit(grip, 1, .6f, .01f) == limit);
    grip = phys::estimateSteeringGrip(grip, 0.0f, dt);
    CHECK(phys::steeringGripLimit(grip, 1, .6f, .01f) == limit);
    grip = phys::estimateSteeringGrip(grip, 0.0f, dt);
    CHECK(phys::steeringGripLimit(grip, 1, .6f, .01f) < limit);
}

TEST_CASE("the existing keyboard curve is unchanged for a supplied authority") {
    for (float limit : {.13294f, 1.0f}) {
        phys::KeyboardSteering control;
        float steer = 0.0f;
        for (int tick = 1; tick <= 18; ++tick) {
            steer = control.update(1, 100 / 3.6f, 2.8f, .6f, phys::World::kStep, steer, limit);
            if (tick == 5) CHECK(steer == doctest::Approx(.00836f).epsilon(.004));
            if (tick == 8) CHECK(steer == doctest::Approx(.08180f).epsilon(.004));
            if (tick == 9) CHECK(steer == doctest::Approx(std::min(limit, .16330f)).epsilon(.004));
        }
        CHECK(steer == doctest::Approx(limit));
    }
}
