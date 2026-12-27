#include "vehicle_test.hpp"
#include "gen/motorcycle.hpp"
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

TEST_CASE("sedan forty percent torque boost improves highway speed with the same gearing and drag") {
    struct Result {
        float fifty, hundred, top;
    };
    const auto measure = [](bool tune) {
        auto spec = gen::carSpec(gen::Model::Sedan);
        if (!tune) spec.torqueNm /= 1.4f;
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
    REQUIRE(now.hundred > 0);
    CHECK(now.fifty < old.fifty);
    CHECK(now.fifty > old.fifty * .65f);
    CHECK(now.hundred < old.hundred);
    CHECK(now.hundred > old.hundred * .60f);
    CHECK(now.top > old.top + 5);
    CHECK(now.top >= 160);
    CHECK(now.top < 260);
}

TEST_CASE("Saetta delivers 500 hp with speed-dependent downforce on the runway") {
    const auto spec=gen::carSpec(gen::Model::Saetta);
    CHECK(phys::kV8PeakTorqueAtPower*phys::kV8PeakRpm*6.283185307f/60.f/745.699872f == doctest::Approx(500.f));
    CHECK(phys::wingLoad(0)==0);
    CHECK(phys::wingLoad(-30)==0);
    CHECK(phys::wingLoad(60)==doctest::Approx(4*phys::wingLoad(30)));
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle car(world,spec,{0,.3f,0},0);
    vehicle_test::run(world,car,{},1);
    float hundred=0, twoHundred=0;
    for (int i=1;i<=450;++i) {
        vehicle_test::run(world,car,{1},.1f);
        const float kph=car.forwardSpeed()*3.6f;
        if (!hundred && kph>=100.f) hundred=i*.1f;
        if (!twoHundred && kph>=200.f) twoHundred=i*.1f;
    }
    MESSAGE("V8 0-100 ",hundred," s, 0-200 ",twoHundred," s, at 45 s ",car.forwardSpeed()*3.6f," km/h");
    CHECK(hundred>0);
    CHECK(hundred<6.f);
    CHECK(twoHundred>hundred);
    CHECK(car.forwardSpeed()*3.6f>250.f);
    CHECK(car.wheelsOnGround()==4);
}

TEST_CASE("motorcycles accelerate and bank with two centred tyres and paired punctures") {
    for (const auto m : {gen::Model::CafeBike, gen::Model::CruiserBike}) {
        CAPTURE(int(m));
        phys::World w;
        vehicle_test::floor(w);
        phys::Vehicle bike(w, gen::carSpec(m), {0,.25f,0}, 0);
        vehicle_test::run(w, bike, {}, 1.f);
        const auto wheels = bike.wheels();
        for (int axle : {0,2}) {
            CHECK(wheels[axle][3].x == 0.f);
            CHECK(std::abs(wheels[axle][3].z) == doctest::Approx(bike.spec().wheelbase * .5f));
            CHECK(std::abs(wheels[axle][3].y - bike.spec().wheelR) < .1f);
        }
        vehicle_test::run(w, bike, {1}, 4.f);
        CHECK(bike.forwardSpeed() > 8.f);
        vehicle_test::run(w, bike, {.35f,.48f,false}, .7f);
        CHECK(bike.renderSway().y > 0.f);
        CHECK(bike.body(1.f)[1].y > .85f);
        bike.puncture(1);
        CHECK((bike.flat(0) && bike.flat(1)));
        CHECK_FALSE((bike.flat(2) || bike.flat(3)));
        const auto rider = gen::bike::rider(m);
        REQUIRE_FALSE(rider.empty());
        const auto hasVertexNear = [&](glm::vec3 point, float radius) {
            return std::any_of(rider.begin(),rider.end(),[&](const auto& v) {
                return glm::distance(v.pos,point) < radius;
            });
        };
        CHECK(hasVertexNear(gen::carEye(m), .17f));
        CHECK(hasVertexNear(gen::carCabin(m).seat, .13f));
        CHECK(hasVertexNear({.374f, m == gen::Model::CafeBike ? 1.05f : 1.234f, .25f}, .11f));
    }
}
