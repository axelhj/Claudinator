#include "audio/effects.hpp"
#include "audio/mixer.hpp"
#include "vehicle_test.hpp"
#include "cars.hpp"
#include "gen/parking_pose.hpp"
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

TEST_CASE("motorcycle controls smooth taps and reversals through the transition to lean steering") {
    float firstLean = 0.f;
    for (auto model : {gen::Model::CafeBike, gen::Model::CruiserBike}) {
        for (const float speed : {2.f, 5.55f, 18.f, 30.f}) {
            CAPTURE(model);
            CAPTURE(speed);
            phys::World w;
            steering_test::runway(w);
            phys::Vehicle bike(w, gen::carSpec(model), {0,.25f,0}, 0);
            steering_test::accelerate(w, bike, speed);
            const auto turn = [&](float side) {
                steering_test::step(w, bike, {.steer = side, .keys = true});
            };
            turn(1);
            CHECK(bike.steering() > 0.f);
            CHECK(bike.steering() < .05f);
            for (int i = 1; i < 6; ++i) turn(1);
            const float tap = bike.steering(), lean = bike.renderSway().y;
            turn(0);
            CHECK(bike.steering() > .85f * tap);
            if (speed == 18.f) {
                if (model == gen::Model::CafeBike) firstLean = lean;
                else CHECK(lean < firstLean); // The heavier cruiser takes longer to bank.
            }
            float maximum = 0.f, cornerG = 0.f;
            for (int i = 0; i < 75; ++i) {
                const float v=bike.forwardSpeed();
                turn(1);
                const float g=v*v*std::tan(bike.steering()*phys::Vehicle::kMaxSteer)/(9.81f*bike.spec().wheelbase);
                cornerG=std::max(cornerG,g);
                maximum = std::max(maximum, bike.steering());
            }
            const float held = bike.steering();
            MESSAGE("motorcycle ", int(model), " at ", speed, " m/s, tap ", tap, " max ", maximum,
                    " lean ", bike.renderSway().y, " standing ", bike.body(1.f)[1].y);
            CHECK(held > tap);
            if (speed <= 2.f) CHECK(held > .6f);
            if (speed >= 18.f) {
                // No pedal here. Rolling off releases the 20% drive reserve.
                // Bound lateral demand on both wheelbases at their actual speed.
                CHECK(cornerG>1.10f);
                CHECK(cornerG<=1.251f);
                CHECK(maximum < .09f/.8f);
                CHECK(bike.renderSway().y > .35f);
                CHECK(bike.body(1.f)[1].y > .9f);
            }
            turn(-1);
            CHECK(bike.steering() > .6f * held);
            for (int i = 0; i < 36; ++i) turn(-1);
            CHECK(bike.steering() < 0.f);
            for (int i = 0; i < 60; ++i) turn(0);
            CHECK(std::abs(bike.steering()) < .015f);
            CHECK(std::abs(bike.renderSway().y) < .02f);
        }
    }
}

TEST_CASE("motorcycle wheelies lift real front contacts and land with automated and manual full throttle") {
    using phys::BikePitch;
    CHECK(phys::bikePitch(true, true) == BikePitch::Lift);
    CHECK(phys::bikePitch(false, true) == BikePitch::Lift);
    CHECK(phys::bikePitch(true, false) == BikePitch::Lower);
    CHECK(phys::bikePitch(false, false) == BikePitch::Neutral);
    for (auto model : {gen::Model::CafeBike, gen::Model::CruiserBike, gen::Model::SuperBike}) {
        CAPTURE(model);
        for (bool autoThrottle : {false, true}) {
            CAPTURE(autoThrottle);
            phys::World w;
            vehicle_test::floor(w);
            phys::Vehicle bike(w, gen::carSpec(model), {0,.25f,0}, 0);
            steering_test::accelerate(w, bike, autoThrottle ? 3.f : 0.f);
            float peak = 0.f, highest = 0.f;
            int lifted = 0, airborne = 0, last = 0;
            for (int tick = 0; tick < 150; ++tick) {
                const auto pitch = autoThrottle ? (tick < 2 ? BikePitch::Lift : BikePitch::Neutral)
                                                : (tick < 38 ? BikePitch::Lift : BikePitch::Lower);
                steering_test::step(w, bike, {.throttle = 1.f, .keys = !autoThrottle, .pitch = pitch});
                const auto body = bike.body(1.f);
                peak = std::max(peak, body[2].y);
                const auto wheels = bike.wheels();
                const float front = (body * wheels[0][3]).y - bike.spec().wheelR;
                const float rear = (body * wheels[2][3]).y - bike.spec().wheelR;
                highest = std::max(highest, front);
                if (front > .1f && rear < .08f && bike.wheelsOnGround() == 2) {
                    ++lifted;
                    last = tick;
                }
                airborne += bike.wheelsOnGround() == 0;
            }
            MESSAGE("motorcycle ", int(model), " auto ", autoThrottle, " peak ", peak, " front clearance ",
                    highest, " m, rear only ", lifted, " ticks, last ", last, ", airborne ", airborne);
            CHECK(peak > .24f);
            CHECK(peak < .51f);
            CHECK(highest > .22f);
            CHECK(lifted > 10);
            CHECK(airborne == 0);
            CHECK(last < (autoThrottle ? 108 : 82));
            CHECK(bike.wheelsOnGround() == 4);
            CHECK(std::abs(bike.body(1.f)[2].y) < .09f);
            CHECK(bike.forwardSpeed() > 4.f);
        }
    }
}

TEST_CASE("motorcycle wheelie assist rejects ordinary starts, partial throttle, braking and high speed") {
    for (int scenario : {0, 1, 2, 3, 4}) {
        CAPTURE(scenario);
        phys::World w;
        steering_test::runway(w);
        const auto model = scenario == 4 ? gen::Model::Sedan : gen::Model::CafeBike;
        phys::Vehicle v(w, gen::carSpec(model), {0,.25f,0}, 0);
        steering_test::accelerate(w, v, scenario == 3 ? 101.f/3.6f : 0.f);
        float pitch = 0;
        for (int i = 0; i < 95; ++i) {
            steering_test::step(w, v, {.throttle = scenario == 1 ? .75f : 1.f, .keys = true, .brake = scenario == 2,
                                       .pitch = scenario == 0 ? phys::BikePitch::Neutral : phys::BikePitch::Lift});
            pitch = std::max(pitch, v.body(1.f)[2].y);
        }
        CHECK(pitch < .14f);
    }
}

TEST_CASE("parked cars retain both grades and stay planted on entry") {
    float maxRise = 0.f, maxSpeed = 0.f;
    for (const auto model : {gen::Model::Sedan,gen::Model::Saetta,gen::Model::BoxVan}) {
        for (const auto grade : {glm::vec2(.0f),glm::vec2(-.18f,.15f),glm::vec2(.12f,-.2f)}) {
            INFO("Vehicle " << int(model) << " grades " << grade.x << ", " << grade.y);
            phys::World world;
            Cars cars(world);
            gen::CellColliders cell;
            cell.cell = {0,0};
            const auto floor = [&](float x,float z) { return 12.f + (x-32.f)*grade.x + (z-32.f)*grade.y; };
            for (float x : {0.f,64.f}) {
                const float end = 64.f-x;
                for (auto v : {glm::vec2(x,x),glm::vec2(x,end),glm::vec2(end,x)})
                    cell.triangles.push_back({v.x,floor(v.x,v.y),v.y});
            }
            world.addStatic(cell);
            gen::Plant p{model,{32,12,32},.47f};
            gen::seatParkedCar(p,[&](double x,double z) {
                return floor(float(32 + x*std::cos(p.yaw)+z*std::sin(p.yaw)),
                             float(32 - x*std::sin(p.yaw)+z*std::cos(p.yaw)));
            });
            const float scale = gen::packPlants({p}).data.front().scale * 0x1p24f;
            CHECK((std::fmod(scale,4096.f)-2048.f)/2048.f == float(p.pitch));
            CHECK((std::floor(scale/4096.f)-2048.f)/2048.f == float(p.roll));
            const auto parked = p;
            if (model==gen::Model::BoxVan) { p.pos.y -= .085f; p.roll = 0.f; }
            cell.cars.push_back(p);
            cars.addCell(cell);
            REQUIRE(cars.enter(p.pos+glm::vec3(1.37f,0,0)));
            auto& vehicle = *cars.driven();
            const auto body = vehicle.body(1);
            CHECK(glm::distance(parked.pos,vehicle.position()) < .002f);
            for (const auto& wheel : vehicle.wheels()) {
                const auto at = body*(wheel[3]-glm::vec4(0,vehicle.spec().wheelR,0,0));
                CHECK(std::abs(at.y-floor(at.x,at.z)) < .002f);
            }
            const auto normal = glm::normalize(glm::vec3(-grade.x,1.f,-grade.y));
            for (int tick=0;tick<30;++tick) {
                vehicle_test::run(world,vehicle,{.handbrake=true},phys::World::kStep);
                maxRise = std::max(maxRise,glm::dot(vehicle.position()-parked.pos,normal));
                maxSpeed = std::max(maxSpeed,glm::dot(vehicle.velocity(),normal));
                REQUIRE(vehicle.wheelsOnGround() == 4);
            }
        }
    }
    MESSAGE("Parked activation peak rise ",maxRise," m, upward speed ",maxSpeed," m/s");
    CHECK(maxRise < .02f);
    CHECK(maxSpeed < .4f);
}

TEST_CASE("a knocked parked car keeps its rotation and motion when hit again") {
    phys::World world;
    Cars cars(world);
    gen::CellColliders cell;
    cell.cell = {0,0};
    cell.cars.push_back({gen::Model::Sedan,{20,1,20}});
    cars.addCell(cell);
    JPH::BodyID id;
    glm::vec3 point;
    REQUIRE(world.castRay({20,5,20},{0,-1,0},10.f,id,point));
    const auto rot = JPH::Quat::sRotation(JPH::Vec3::sAxisZ(),.61f);
    world.bodies().SetRotation(id,rot,JPH::EActivation::Activate);
    world.bodies().SetLinearAndAngularVelocity(id,{2.f,1.f,0.f},{0.f,0.f,.4f});
    auto* car = cars.target(id);
    REQUIRE(car);
    CHECK(car->body(1)[1].x == doctest::Approx(-std::sin(.61f)));
    CHECK(car->velocity() == glm::vec3(2,1,0));
    CHECK(world.bodies().GetAngularVelocity(car->id()).GetZ() == doctest::Approx(.4f));
}

TEST_CASE("Saetta exhaust has a distinct loaded growl in the chase mix") {
    const auto levels=[](float load) {
        audio::Mixer mixer;
        mixer.setListener({{0,1.8,-6.5},{1,0,0}});
        auto engine=std::make_unique<audio::Engine>(42);
        engine->set(4500.f,load,audio::Engine::Layout::V8);
        mixer.play(std::move(engine),{0,.6,-1.1},.9f,250.f);
        std::vector<float> samples(audio::kRate);
        mixer.render(samples.data(),audio::kRate/2);
        mixer.render(samples.data(),audio::kRate/2);
        double energy=0, bass=0;
        float peak=0;
        audio::LowPass body;
        for (std::size_t i=0;i<samples.size();i+=2) {
            const float s=samples[i],low=body(s,180.f);
            energy+=s*s;
            bass+=low*low;
            peak=std::max(peak,std::abs(s));
        }
        CHECK(peak<.8f);
        CHECK(bass>.25*energy);
        return std::sqrt(2*energy/samples.size());
    };
    const auto power=levels(1.f);
    CHECK(power>.36);
    CHECK(power>1.8*levels(0.f));
}
