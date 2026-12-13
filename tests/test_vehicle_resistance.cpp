#include "vehicle_test.hpp"
#include "steering_scenarios.hpp"
#include <doctest.h>
TEST_CASE("vehicle resistance is quadratic and box vans have more drag than coupes") {
    const auto sedan = gen::carSpec(gen::Model::Sedan);
    CHECK(phys::resistanceForce(sedan, 40, false) == doctest::Approx(4 * phys::resistanceForce(sedan, 20, false)));
    CHECK(phys::resistanceForce(sedan, -20, true) == phys::resistanceForce(sedan, 20, true));
    CHECK(phys::resistanceForce(gen::carSpec(gen::Model::BoxVan), 30, true) >
          phys::resistanceForce(gen::carSpec(gen::Model::Coupe), 30, true));
}
TEST_CASE("vehicle profiles accelerate and settle to class-dependent highway speeds") {
    for (auto model :
         {gen::Model::Sedan, gen::Model::Coupe, gen::Model::Suv, gen::Model::Van, gen::Model::BoxVan}) {
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle car(world, gen::carSpec(model), {0, .3f, 0}, 0);
        vehicle_test::run(world, car, {}, 1);
        float t72 = 0, t100 = 0;
        for (int step = 0; step < 600; ++step) {
            vehicle_test::run(world, car, {1}, .1f);
            if (t72 == 0 && car.forwardSpeed() >= 20) t72 = (step + 1) * .1f;
            if (t100 == 0 && car.forwardSpeed() >= 100 / 3.6f) t100 = (step + 1) * .1f;
        }
        const float speed = car.forwardSpeed();
        MESSAGE("model " << int(model) << ": 0-72 " << t72 << "s; 0-100 " << t100 << "s; at60s " << speed * 3.6f
                         << "km/h");
        CHECK(t72 > 0);
        CHECK(t100 > 0);
        CHECK(speed * 3.6f > 110);
        CHECK(speed * 3.6f < (model == gen::Model::Coupe ? 400 : 260));
        vehicle_test::run(world, car, {}, 5);
        CHECK(car.forwardSpeed() < speed);
    }
}

TEST_CASE("modest extra power improves overtaking without changing resistance") {
    for (auto model :
         {gen::Model::Sedan, gen::Model::Coupe, gen::Model::Suv, gen::Model::Van, gen::Model::BoxVan}) {
        const auto measure = [&](bool previous) {
            auto spec = gen::carSpec(model);
            if (previous) spec.torqueNm /= 1.12f;
            phys::World world;
            steering_test::runway(world);
            phys::Vehicle car(world, spec, {0, .3f, 0}, 0);
            int at80 = 0, at120 = 0;
            for (int i = 0; i < 60; ++i)
                steering_test::step(world, car, {});
            for (int tick = 1; tick <= 3600 && !at120; ++tick) {
                steering_test::step(world, car, {1});
                if (!at80 && car.forwardSpeed() >= 80 / 3.6f) at80 = tick;
                if (car.forwardSpeed() >= 120 / 3.6f) at120 = tick;
            }
            REQUIRE(at80 > 0);
            REQUIRE(at120 > at80);
            return (at120 - at80) * phys::World::kStep;
        };
        const float before = measure(true), after = measure(false);
        CAPTURE(model);
        CAPTURE(before);
        CAPTURE(after);
        MESSAGE("80-120km/h " << before << " -> " << after << " seconds");
        CHECK(after < before);
        CHECK(after > before * .70f);
    }
}

TEST_CASE("sedan highway output broadens without extra peak torque or launch shove") {
    struct Result {
        float fifty, hundred, top;
    };
    const auto measure = [](bool tune) {
        auto spec = gen::carSpec(gen::Model::Sedan);
        spec.broadTorque = tune;
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle car(world, spec, {0, .3f, 0}, 0);
        Result out{};
        for (int i = 0; i < 60; ++i)
            steering_test::step(world, car, {});
        for (int tick = 1; tick <= 7200; ++tick) {
            steering_test::step(world, car, {1});
            if (!out.fifty && car.forwardSpeed() >= 50 / 3.6f) out.fifty = tick / 60.f;
            if (!out.hundred && car.forwardSpeed() >= 100 / 3.6f) out.hundred = tick / 60.f;
        }
        out.top = car.forwardSpeed() * 3.6f;
        return out;
    };
    const auto old = measure(false), now = measure(true);
    MESSAGE("sedan 0-50 " << old.fifty << " -> " << now.fifty << "; 0-100 " << old.hundred << " -> " << now.hundred
                          << "; 120s speed " << old.top << " -> " << now.top);
    REQUIRE(old.fifty > 0);
    CHECK(now.fifty == doctest::Approx(old.fifty).epsilon(.05));
    CHECK(now.hundred > old.hundred * .90f);
    CHECK(now.top > old.top + 2);
    CHECK(now.top < old.top * 1.12f);
}
