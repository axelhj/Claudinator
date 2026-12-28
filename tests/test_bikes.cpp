#include "vehicle_test.hpp"
#include "steering_scenarios.hpp"

#include <doctest.h>
#include <cmath>

TEST_CASE("motorcycle launches meter full throttle to avoid rear wheelspin") {
    for (const auto& spec : {gen::carSpec(gen::Model::CruiserBike), gen::carSpec(gen::Model::CafeBike),
                             gen::carSpec(gen::Model::CafeBike, gen::kCrimson)}) {
        for (const bool paved : {true, false}) {
            CAPTURE(spec.torqueNm); CAPTURE(paved);
            phys::World world;
            steering_test::runway(world);
            phys::Vehicle bike(world, spec, {0, .25f, 0}, 0.f);
            vehicle_test::run(world, bike, {}, 1.f);
            float peak = 0.f, mean = 0.f, slide = 0.f;
            for (int tick = 0; tick < 180; ++tick) {
                steering_test::step(world, bike, {.throttle=1.f, .keys=true, .asphalt=paved});
                peak = std::max(peak, bike.bikeWheelspin());
                mean += bike.bikeWheelspin() / 180.f;
                slide = std::max(slide, bike.bikeSlide());
            }
            MESSAGE("launch ", spec.torqueNm, " Nm, paved ", paved, ", 3s ", bike.forwardSpeed(),
                    " m/s, peak/mean wheelspin ", peak, " / ", mean, " m/s");
            CHECK_FALSE(bike.riderFalls());
            CHECK(peak < .25f);
            CHECK(mean < .05f);
            CHECK(slide == 0.f);
            CHECK(bike.forwardSpeed() > (paved ? 9.f : 5.f));
        }
    }
}

TEST_CASE("motorcycle accelerator can be released and reapplied in a slow bend") {
    for (const bool paved : {true, false}) {
        for (const float coastAt : {1.f, 3.f, 7.f}) {
            CAPTURE(paved); CAPTURE(coastAt);
            phys::World world;
            steering_test::runway(world);
            phys::Vehicle bike(world, gen::carSpec(gen::Model::CafeBike, gen::kScarlet), {0,.25f,0}, 0.f);
            vehicle_test::run(world, bike, {}, 1.f);
            for (int tick = 0; tick < 240 && bike.forwardSpeed() < coastAt; ++tick)
                steering_test::step(world, bike, {.throttle=1.f, .asphalt=paved});
            REQUIRE(bike.forwardSpeed() >= coastAt);
            const auto v = bike.forwardSpeed();
            float peak = 0.f, slide = 0.f;
            for (int tick = 0; tick < 120; ++tick) {
                steering_test::step(world, bike, {.throttle=tick < 15 ? 0.f : 1.f, .steer=.23f, .asphalt=paved});
                peak = std::max(peak, bike.bikeWheelspin());
                slide = std::max(slide, bike.bikeSlide());
            }
            MESSAGE("reopen ", v, " paved ", paved, " peak ", peak, " slide ", slide, " end speed ", bike.forwardSpeed());
            CHECK(peak < .75f);
            CHECK(slide == 0.f);
            CHECK(bike.forwardSpeed() > v + 2.f);
        }
    }
}

TEST_CASE("motorcycle engines settle against drag in top gear on level asphalt") {
    struct Case { gen::Model model; glm::vec3 paint; float target; };
    for (const auto& test : {Case{gen::Model::CruiserBike,gen::kScarlet,180},
                             Case{gen::Model::CafeBike,{},230},
                             Case{gen::Model::CafeBike,gen::kCrimson,280}}) {
        phys::World world;
        steering_test::runway(world);
        const auto spec=gen::carSpec(test.model,test.paint);
        phys::Vehicle bike(world,spec,{0,.25f,0},0);
        vehicle_test::run(world,bike,{},1);
        float hundred=0,previous=0;
        for (int tick=1;tick<=3600;++tick) {
            steering_test::step(world,bike,{.throttle=1.f,.keys=true});
            if (!hundred && bike.forwardSpeed()*3.6f>=100.f) hundred=tick*phys::World::kStep;
            if (tick==3000) previous=bike.forwardSpeed()*3.6f;
        }
        const float kph=bike.forwardSpeed()*3.6f;
        MESSAGE("bike target ",test.target," km/h, 0-100 ",hundred," s, 50/60 s ",previous," / ",kph,
                " km/h, rpm ",bike.rpm(),", road load ",phys::resistanceForce(spec,kph/3.6f,true)*kph/3600.f," kW");
        CHECK(hundred>0.f);
        CHECK(std::abs(kph-test.target)<3.f);
        CHECK(std::abs(kph-previous)<1.f);
        CHECK(bike.rpm()<.99f*spec.maxRpm);
        CHECK(bike.wheelsOnGround()==4);
        vehicle_test::run(world,bike,{},1);
        CHECK(bike.forwardSpeed()*3.6f<kph-5.f);
    }
}

TEST_CASE("motorcycle authority opens to one g with small bar angles at speed") {
    for (const auto model : {gen::Model::CafeBike,gen::Model::CruiserBike}) {
        for (const float speed : {18.f, model==gen::Model::CafeBike ? 60.f : 42.f}) {
            CAPTURE(model); CAPTURE(speed);
            phys::World world;
            steering_test::runway(world);
            phys::Vehicle bike(world,gen::carSpec(model,gen::kScarlet),{0,.25,0},0.f);
            steering_test::accelerate(world,bike,speed);
            float early=0.f,steady=0.f;
            for (int tick=1;tick<=90;++tick) {
                const auto before=bike.velocity();
                steering_test::step(world,bike,{.steer=1.f,.keys=true});
                const auto right=glm::vec3(bike.body(1.f)[0]);
                const float g=-glm::dot(bike.velocity()-before,right)/(9.81f*phys::World::kStep);
                if (tick>15 && tick<=30) early+=g/15.f;
                if (tick>75) steady+=g/15.f;
            }
            const auto bar=bike.steering()*phys::Vehicle::kMaxSteer;
            MESSAGE("at ",bike.forwardSpeed()*3.6f," km/h, cornering ",early," -> ",steady," g, bars ",glm::degrees(bar)," deg");
            CHECK(early>.45f);
            CHECK(early<.8f);
            CHECK(steady>.93f);
            CHECK(steady<1.07f);
            CHECK(bike.bikeSlide()==0.f);
            CHECK(bar>0.f);
            if (speed>40.f) CHECK(glm::degrees(bar)<.65f);
            CHECK(bike.wheelsOnGround()==4);
        }
    }
}

TEST_CASE("motorcycle rear breakaway persists after unlocking the brake and clears at walking pace") {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle bike(world,gen::carSpec(gen::Model::CafeBike),{0,.25,0},0.f);
    steering_test::accelerate(world,bike,27.f);
    vehicle_test::run(world,bike,{.steer=1.f,.keys=true},1.5f);
    CHECK(bike.bikeSlide()==0.f);
    vehicle_test::run(world,bike,{.steer=1.f,.handbrake=true,.keys=true},.26f);
    vehicle_test::run(world,bike,{.keys=true},.45f);
    CHECK(bike.bikeSlide()>.7f);
    CHECK(bike.riderFalls());
    CHECK(bike.grip(2)<.5f);
    CHECK(std::abs(glm::dot(bike.velocity(),glm::vec3(bike.body(1.f)[0])))>3.f);
    vehicle_test::run(world,bike,{.keys=true,.brake=true},10.f);
    CHECK(glm::length(bike.velocity())<4.f);
    CHECK(bike.bikeSlide()==0.f);
    CHECK_FALSE(bike.riderFalls());
}
