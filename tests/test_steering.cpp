#include "vehicle_test.hpp"

#include <doctest.h>

#include <cmath>

using vehicle_test::floor;
using vehicle_test::run;

TEST_CASE("vehicle: highway steering builds progressively without an angle jump") {
    constexpr float speed = 100.0f / 3.6f;
    CHECK(phys::keyGain(19.0f, false) == doctest::Approx(1.0f));
    CHECK(phys::keyGain(speed, false) == doctest::Approx(phys::kLightSteer));
    CHECK(phys::keyGain(speed, true) == doctest::Approx(1.0f));
    CHECK(phys::keyLimit(speed, true) > 2.5f * phys::keyLimit(speed, false));
    for (const float side : {-1.0f, 1.0f}) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -190.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (float t = 0.0f; car.forwardSpeed() < speed && t < 20.0f; t += 0.1f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
        REQUIRE(car.forwardSpeed() >= speed);
        const float h0 = car.heading();
        const phys::DriveInput steer{.throttle = .3f, .steer = side, .keys = true};
        for (int step = 0; step < 5; ++step) {
            run(w, car, steer, phys::World::kStep);
            CHECK(std::abs(car.steering()) < .01f);
        }
        const float swerve = phys::roadSteeringLimit(car.forwardSpeed(), car.spec().wheelbase);
        run(w, car, steer, phys::World::kStep);
        CHECK(side * car.steering() > 0);
        CHECK(side * car.steering() <= swerve);
        run(w, car, steer, .2f);
        CHECK(std::abs(std::remainder(car.heading() - h0, 6.2831853f)) > .01f);
    }
}

TEST_CASE("vehicle: a highway tap nudges centimetres and a held steer clears a lane") {
    for (const float held : {5.0f * phys::World::kStep, .80f}) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -190.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        while (car.forwardSpeed() < 100.0f / 3.6f) run(w, car, {1.0f}, 0.1f);
        run(w, car, {.3f, 1.0f, false, true}, held);
        run(w, car, {.3f, 0.0f, false, true}, 1.25f - held);
        const float lateral = std::abs(car.position().x);
        MESSAGE("after a " << held << " s input: moved " << lateral << " m sideways in1.25 seconds");
        CAPTURE(held);
        CAPTURE(lateral);
        if (held < .1f) {
            CHECK(lateral > .01f);
            CHECK(lateral < .20f);
        } else CHECK(lateral > 1.8f);                                                      
    }
}

TEST_CASE("vehicle: the service brakes can stop every body type from 100 km/h") {
    for (const auto model : {gen::Model::Sedan, gen::Model::Coupe, gen::Model::Suv, gen::Model::Van, gen::Model::BoxVan}) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(model), {0.0f, .3f, -190.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (int i = 0; i < 200 && car.forwardSpeed() < 100.0f / 3.6f; ++i) run(w, car, {1.0f}, .1f);
        REQUIRE(car.forwardSpeed() >= 100.0f / 3.6f);
        const float start = car.position().z;
        for (int i = 0; i < 240 && car.forwardSpeed() > .5f; ++i)
            run(w, car, {.brake = true}, phys::World::kStep);
        MESSAGE("model " << int(model) << " stopped in " << car.position().z - start << " m");
        CHECK(car.forwardSpeed() <= .5f);
        CHECK(car.position().z - start < 42.0f);
    }
}

TEST_CASE("vehicle: in town (40-60 km/h) full lock from the keys turns tightly, and the steering answers quickly") {
                                                                              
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
    CHECK(r40 < 25.0f);
    CHECK(r58 < 44.0f);
}

TEST_CASE("vehicle: at highway speed an immediate countersteer retains authority after a swerve") {
    const auto counter = [](float gap) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -190.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (float t = 0.0f; car.forwardSpeed() < 25.0f && t < 20.0f; t += 0.1f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
        run(w, car, {0.3f, 1.0f, false, true}, 0.6f);
        run(w, car, {0.3f, 0.0f, false, true}, gap);
        for (int step = 0; step < 15; ++step)
            run(w, car, {0.3f, -1.0f, false, true}, phys::World::kStep);
        return car.steering();
    };
    const float quick = counter(0.1f), late = counter(1.5f);
    CHECK(quick < -.01f);
    CHECK(late < -.01f);
    CHECK(std::abs(late) < .08f);
}
