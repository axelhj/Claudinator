#include "cars.hpp"
#include "vehicle_test.hpp"
#include "steering_scenarios.hpp"
#include "burn_afterglow.hpp"

#include <doctest.h>

#include <array>
#include <cmath>

using vehicle_test::floor;
using vehicle_test::run;

TEST_CASE("vehicle: settles on its wheels, drives, steers, brakes") {
    phys::World w;
    floor(w);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, 0.0f}, 0.0f);
    run(w, car, {}, 2.0f);
    MESSAGE("settled at y " << car.position().y);
    CHECK(car.position().y == doctest::Approx(0.0f).epsilon(0.1));                               
    CHECK(std::abs(car.position().y) < 0.12f);
    const glm::mat4 b = car.body(1.0f);
    CHECK(glm::vec3(b[1]).y > 0.99f);            

                                          
    const auto wheels = car.wheels();
    const gen::CarSpec s = car.spec();
    CHECK(wheels[0][3].x == doctest::Approx(s.track).epsilon(0.05));
    CHECK(wheels[0][3].z == doctest::Approx(s.wheelbase * 0.5f).epsilon(0.05));
    CHECK(std::abs(wheels[0][3].y - s.wheelR) < 0.1f);

    run(w, car, {1.0f, 0.0f, false}, 4.0f);
    CHECK(car.forwardSpeed() > 8.0f);
    CHECK(car.position().z > 10.0f);
    CHECK(std::abs(car.position().x) < 1.0f);             

                                                                                          
    const float before = car.heading();
    run(w, car, {0.5f, 1.0f, false}, 1.5f);
    CHECK(car.position().x < -1.0f);
    CHECK(std::remainder(car.heading() - before, 6.2831853f) > 0.2f);

    run(w, car, {-1.0f, 0.0f, false}, 4.0f);                          
    CHECK(car.forwardSpeed() < 0.5f);
    CHECK(glm::vec3(car.body(1.0f)[1]).y > 0.9f);                  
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
    CHECK(cars.hidden().empty());                                       

    CHECK_FALSE(cars.enter({30.0f, 0.0f, 20.0f}));                          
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
    for (int i = 0; i < 6 * 60; ++i) {                                     
        cars.drive({1.0f, 0.0f, false}, phys::World::kStep);
        w.step();
        cars.afterStep();
        cars.hurt(w.takeCrashes(), phys::World::kStep);
        cars.update(cars.driven()->position());
    }
                                                              
    const float knocked = cars.damage(id);
    MESSAGE("damage after the crash ", knocked);
    CHECK(knocked > 0.05f);
    CHECK(knocked < 0.6f);
    const phys::Crash hard{cars.driven()->id(), JPH::BodyID(), {1.0f, 0.0f, 0.0f}, 25.0f};
    std::vector<fx::Source> fires;
    cars.fires(fires);
    CHECK(fires.empty());                        
    cars.hurt({hard, hard}, phys::World::kStep);
    CHECK(cars.damage(id) == 1.0f);
    CHECK(cars.smoking(id) < 0.0f);                                 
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
    CHECK(fires[0].fire > 0.9f);                             
    CHECK(cars.damage(id + 1) == 1.0f);                
    CHECK(cars.hidden().size() == 2);                                                  
    draws.clear();
    cars.draws(1.0f, draws);
    CHECK(draws.size() == 2);

    const glm::vec3 car = cars.driven()->position(), out = cars.leave();
    CHECK_FALSE(cars.driving());
    CHECK(glm::distance(glm::vec2(out.x, out.z), glm::vec2(car.x, car.z)) > s.half.x);
    CHECK(out.y == doctest::Approx(0.05f).epsilon(0.1));

    cars.dropCell({0, 0});                                                                
    CHECK(cars.hidden().size() == 1);

                                                                  
    REQUIRE(cars.enter(out));
    CHECK(cars.takeBlasts().empty());
    const glm::vec3 before = cars.driven()->velocity();
    for (int i = 0; i < 6 * 60; ++i) cars.hurt({}, phys::World::kStep);                                
    const std::vector<Cars::Blast> blasts = cars.takeBlasts();
    REQUIRE(blasts.size() == 1);         
    CHECK(blasts[0].id == id);
    CHECK(blasts[0].driven);
    CHECK(!cars.driving());                      
    CHECK(glm::distance(blasts[0].out, blasts[0].at) < 4.0f);
    w.step();
    const phys::Vehicle* shell = nullptr;
    std::vector<phys::Vehicle*> all;
    cars.vehicles(all);
    for (const phys::Vehicle* v : all)
        if (glm::distance(v->position(), blasts[0].at) < 2.0f) shell = v;
    REQUIRE(shell != nullptr);
    CHECK(shell->velocity().y > before.y + 5.0f);              
    CHECK(!cars.enter(blasts[0].out));                               
    std::vector<VehicleDraw> shells;
    cars.draws(1.0f, shells);
    CHECK(std::count_if(shells.begin(), shells.end(), [](const VehicleDraw& d) { return d.burnt; }) == 1);
    fires.clear();
    cars.fires(fires);
    REQUIRE(fires.size() == 1);
    CHECK(fires[0].fire < 0.7f);               
}

TEST_CASE("vehicle: quick off the line; at speed full lock runs wide (the front saturates), no drift") {
    phys::World w;
    floor(w);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -150.0f}, 0.0f);
    run(w, car, {}, 1.0f);
    float t = 0.0f;
    while (car.forwardSpeed() < 20.0f && t < 15.0f) run(w, car, {1.0f, 0.0f, false}, 0.1f), t += 0.1f;
    MESSAGE("0-72 km/h in " << t << " s");
    CHECK(t > 4.0f);
    CHECK(t < 12.0f);                                                        
                                                                                              
                                         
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
    CHECK(radius > 35.0f);                                                     
    CHECK(radius < 80.0f);
    CHECK(slip < 0.1f);             
}

TEST_CASE("vehicle: stays on four wheels in a full-lock turn at speed and over a bump") {
    for (const gen::Model m : {gen::Model::Sedan, gen::Model::Coupe, gen::Model::Suv, gen::Model::Van, gen::Model::BoxVan}) {
        phys::World w;
        floor(w);
        gen::CellColliders bump;                                                      
        bump.cell = {0, 0};
        for (float x0 : {-40.0f, 0.0f})
            for (const auto [za, zb, ya, yb] : {std::array{39.0f, 40.0f, 0.0f, 0.2f}, std::array{40.0f, 41.0f, 0.2f, 0.0f}})
                bump.triangles.insert(bump.triangles.end(), {{x0, ya, za}, {x0, yb, zb}, {x0 + 40, ya, za},
                                                             {x0 + 40, ya, za}, {x0, yb, zb}, {x0 + 40, yb, zb}});
        w.addStatic(bump);
        phys::Vehicle car(w, gen::carSpec(m), {0.0f, 0.3f, 20.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        w.bodies().SetLinearVelocity(car.id(), phys::toJolt(glm::vec3(0,0,35)));
        for (float t = 0.0f; car.position().z < 30.0f && t < 20.0f; t += 0.05f) run(w, car, {1.0f, 0.0f, false}, 0.05f);
        const float bumpSpeed = car.forwardSpeed();
        float air = 0.0f, lift = 0.0f;                                                        
        for (float t = 0.0f; car.position().z < 70.0f && t < 5.0f; t += phys::World::kStep) {
            run(w, car, {1.0f, 0.0f, false}, phys::World::kStep);
            if (car.wheelsOnGround() == 0) air += phys::World::kStep;
            lift = std::max(lift, car.position().y);
        }
        float tilt = 0.0f, light = 0.0f;                                               
        for (int i = 0; i < int(2.0f / phys::World::kStep); ++i) {
            run(w, car, {0.3f, 1.0f, false}, phys::World::kStep);
            tilt = std::max(tilt, std::acos(std::clamp(glm::vec3(car.body(1.0f)[1]).y, -1.0f, 1.0f)));
            if (car.wheelsOnGround() < 4) light += phys::World::kStep;
        }
                                                                                                      
        phys::World w2;
        floor(w2);
        phys::Vehicle keyed(w2, gen::carSpec(m), {0.0f, 0.3f, -190.0f}, 0.0f);
        run(w2, keyed, {}, 1.0f);
        w2.bodies().SetLinearVelocity(keyed.id(), phys::toJolt(glm::vec3(0,0,42)));
        float keyTilt = 0.0f, keyLight = 0.0f;                                                         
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
        CHECK(air < 0.45f);                         
        CHECK(lift < (m == gen::Model::BoxVan ? 0.85f : 0.8f));                                
        CHECK(tilt < 0.15f);                                                          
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
        CHECK(t < (m == gen::Model::Coupe ? 3.5f : 10.0f));
        if (m != gen::Model::Coupe) CHECK(t > 3.5f);
    }
}

TEST_CASE("vehicle: the handbrake swings the tail out; long hard braking locks the wheels") {
    const auto turn = [](bool handbrake) {                                                     
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -150.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        while (car.forwardSpeed() < 16.0f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
        const float h0 = car.heading();
        run(w, car, {0.0f, 1.0f, handbrake}, 1.0f);
        if (handbrake) CHECK(car.grip(2) < 0.2f);
        CHECK(car.grip(0) > 0.9f);                                  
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
    w.bodies().SetLinearVelocity(car.id(), phys::toJolt(glm::vec3(car.body(1.0f)[2]) * 55.0f));             
    run(w, car, {.throttle = -1.0f, .asphalt = false}, 1.0f);
    const float unlocked = car.grip(0);                                            
    CHECK(unlocked > 0.6f);
    run(w, car, {.throttle = -1.0f, .asphalt = false}, phys::Vehicle::kLockAfter);
    MESSAGE("braking 3 s from 55 m/s: " << car.forwardSpeed() << " m/s, grip front " << car.grip(0) << " rear " << car.grip(2));
    REQUIRE(car.forwardSpeed() > 3.0f);
    CHECK(car.grip(0) < 0.9f);                                       
    CHECK(car.grip(0) <= car.grip(2));
    const float locked = car.grip(0);
    run(w, car, {0.0f, 0.0f, false}, 0.1f);
    CHECK(car.grip(0) > locked + 0.25f);                       
}

TEST_CASE("vehicle: a kerb struck sideways at speed rolls it over; slower it tips back") {
    const auto slide = [](float speed, int& trips) {                                           
        phys::World w;
        floor(w);
        gen::CellColliders kerb;
        kerb.cell = {0, 0};
        const float h = 0.15f;
        kerb.triangles = {{4, 0, 0}, {4, h, 0}, {4, 0, 100}, {4, 0, 100}, {4, h, 0}, {4, h, 100},                  
                          {4, h, 0}, {60, h, 0}, {4, h, 100}, {4, h, 100}, {60, h, 0}, {60, h, 100}};            
        w.addStatic(kerb);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, 50.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        w.bodies().SetLinearVelocity(car.id(), JPH::Vec3(speed, 0.0f, 0.0f));
        run(w, car, {}, 4.0f);
        trips = car.trips();
        return glm::vec3(car.body(1.0f)[1]).y;                                         
    };
    int fastTrips = 0, slowTrips = 0;
    const float fast = slide(14.0f, fastTrips), slow = slide(12.5f, slowTrips);
    MESSAGE("up after a kerb at 14 m/s " << fast << " (trips " << fastTrips << "), at 12.5 m/s " << slow << " (trips " << slowTrips << ")");
    CHECK(fastTrips >= 1);
    CHECK(fast < 0.3f);                             
    CHECK(slowTrips >= 1);
    CHECK(slow > 0.95f);                                                                      
}

TEST_CASE("vehicle: landing sideways skids instead of tripping; I flips an upset car back") {
    phys::World w;
    floor(w);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 2.5f, 50.0f}, 0.0f);
                                                                                
    w.bodies().SetLinearVelocity(car.id(), JPH::Vec3(14.0f, 0.0f, 0.0f));
    run(w, car, {}, 3.0f);
    MESSAGE("landed sideways at 14 m/s: up " << glm::vec3(car.body(1.0f)[1]).y << ", trips " << car.trips());
    CHECK(car.trips() == 0);
    CHECK(glm::vec3(car.body(1.0f)[1]).y > 0.95f);
    CHECK_FALSE(car.flip());                                 

                                                               
    phys::Vehicle upset(w, gen::carSpec(gen::Model::Sedan), {20.0f, 2.0f, 0.0f}, 0.0f);
    w.bodies().SetRotation(upset.id(), JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), 3.0f), JPH::EActivation::Activate);
    run(w, upset, {}, 3.0f);
    REQUIRE(glm::vec3(upset.body(1.0f)[1]).y < phys::Vehicle::kUpset);
    CHECK(upset.flip());
    run(w, upset, {}, 3.0f);
    MESSAGE("flipped: up " << glm::vec3(upset.body(1.0f)[1]).y);
    CHECK(glm::vec3(upset.body(1.0f)[1]).y > 0.95f);
}

TEST_CASE("vehicle: dry tires share their grip between cornering and braking") {
    const auto turn = [](bool asphalt, bool brake) {
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan), {0.0, .3, 0.0}, 0.0f);
        steering_test::accelerate(world, car, 60.0f / 3.6f);

        glm::vec2 acceleration(0.0f);
        for (int tick = 1; tick <= 24; ++tick) {
            const auto before = car.velocity();
            steering_test::step(world, car, {.steer = 1.0f, .keys = true, .brake = brake && tick >= 15, .asphalt = asphalt});
            if (tick >= 19) {
                const auto after = car.velocity();
                const glm::vec2 forward = glm::normalize(glm::vec2(before.x, before.z));
                const glm::vec2 delta(after.x - before.x, after.z - before.z);
                const float sample = 1.0f / (6.0f * phys::World::kStep * 9.81f);
                acceleration += glm::vec2(-glm::dot(delta, forward), glm::dot(delta, glm::vec2(-forward.y, forward.x))) * sample;
            }
        }
        return acceleration;
    };
    const auto coast = turn(true, false);
    const auto braking = turn(true, true);
    const auto loose = turn(false, true);
    CHECK(coast.y > 1.0f);
    CHECK(braking.x > .95f);
    CHECK(braking.y > .7f);
    CHECK(braking.y < coast.y);
    CHECK(glm::length(braking) < 1.55f);
    CHECK(glm::length(loose) < glm::length(braking) - .08f);
}

TEST_CASE("vehicle: map teleport resets motion and interpolation without changing identity") {
    phys::World w;
    floor(w);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0, 0.3, 0.0}, 0.43f);
    run(w, car, {1.0f}, 2.0f);
    const auto id = car.id();
    const float heading = car.heading();
    REQUIRE(car.forwardSpeed() > 1.0f);
    const glm::dvec3 target(610024.215, 72.0, -582456.937);
    car.teleport(target);
    CHECK(car.id() == id);
    CHECK(car.heading() == doctest::Approx(heading));
    CHECK(glm::length(car.velocity()) < 0.001f);
    CHECK(glm::distance(car.precisePosition(0.0f), target) < 0.001);
    CHECK(glm::distance(car.precisePosition(), target) < 0.001);
}

TEST_CASE("vehicle: motorway tractor pulls an articulated tandem trailer") {
    phys::World w;
    floor(w);
    phys::Vehicle cab(w,gen::carSpec(gen::Model::Semi),{0.,.12,0.},0.f);
    auto* trailer=cab.trailer();
    REQUIRE(trailer);
    run(w,cab,{},1.5f);
    CHECK(trailer->wheelsOnGround()==4);
    run(w,cab,{1.f,.0f},5.f);
    MESSAGE("rig speed ",cab.forwardSpeed(),", speed at trailer ",trailer->forwardSpeed());
    CHECK(cab.forwardSpeed()>4.f);
    run(w,cab,{.45f,.34f},1.f);
    CHECK(std::abs(cab.heading()-trailer->heading())>.025f);
    const auto a=cab.body(1.f)*glm::vec4(0,1.22f,-1.65f,1);
    const auto b=trailer->body(1.f)*glm::vec4(0,1.22f,5.55f,1);
    CHECK(glm::distance(a,b)<.1f);
}
