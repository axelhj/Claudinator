#include "steering_scenarios.hpp"

#include <doctest.h>
#include <cmath>

TEST_CASE("high-speed bike steering taps under power leave both tyres tracking") {
    struct Run { gen::Model model; glm::vec3 paint; float speed; };
    for (const auto& test : {Run{gen::Model::CruiserBike,{},45.f}, Run{gen::Model::CafeBike,{},55.f},
                             Run{gen::Model::CafeBike,gen::kCrimson,70.f}, Run{gen::Model::SuperBike,{},52.f},
                             Run{gen::Model::SuperBike,{},65.f}, Run{gen::Model::SuperBike,{},75.f},
                             Run{gen::Model::SuperBike,{},87.f}}) {
        CAPTURE(test.model); CAPTURE(test.speed);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(test.model,test.paint),{0,.25f,0},0.f);
        steering_test::accelerate(world,bike,test.speed);

        // A 100 ms tap followed by a release used to spin out the rear in
        // under a second. Repeat to cross shifts, then quickly reverse lean.
        float peakSlip=0.f,peakSlide=0.f,peakG=0.f;
        for (int tick=0;tick<300 && !bike.bikeDown();++tick) {
            const float steer=tick<180 ? (tick%90<6 ? 1.f : 0.f) : (tick%30<15 ? 1.f : -1.f);
            const auto before=bike.velocity();
            steering_test::step(world,bike,{.throttle=1.f,.steer=steer,.keys=true});
            const auto right=glm::vec3(bike.body(1.f)[0]);
            const float lateral=glm::dot(bike.velocity(),right);
            peakSlip=std::max(peakSlip,std::abs(std::atan2(lateral,bike.forwardSpeed())));
            peakSlide=std::max(peakSlide,bike.bikeSlide());
            peakG=std::max(peakG,std::abs(glm::dot(bike.velocity()-before,right))/(9.81f*phys::World::kStep));
        }
        MESSAGE("start ",test.speed*3.6f," km/h, peak slip ",glm::degrees(peakSlip)," degrees, peak ",peakG," g");
        CHECK_FALSE(bike.bikeDown());
        CHECK(peakSlide==0.f);
        CHECK(peakSlip<.01f);
        CHECK(peakG>.2f);
        CHECK(peakG<1.1f);
    }
}

TEST_CASE("high-speed bike settles small disturbances but still falls on rear lock in a bend") {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle bike(world,gen::carSpec(gen::Model::SuperBike),{0,.25f,0},0.f);
    steering_test::accelerate(world,bike,65.f);
    world.bodies().AddLinearAndAngularVelocity(bike.id(),JPH::Vec3(.5f,0,0),JPH::Vec3(0,.15f,0));
    for (int tick=0;tick<90;++tick) steering_test::step(world,bike,{.throttle=1.f,.keys=true});
    REQUIRE_FALSE(bike.bikeDown());
    CHECK(std::abs(glm::dot(bike.velocity(),glm::vec3(bike.body(1.f)[0])))<.1f);

    float steady=0.f;
    for (int tick=0;tick<90;++tick) {
        const auto before=bike.velocity();
        steering_test::step(world,bike,{.throttle=1.f,.steer=1.f,.keys=true});
        const auto right=glm::vec3(bike.body(1.f)[0]);
        steady=std::abs(glm::dot(bike.velocity()-before,right))/(9.81f*phys::World::kStep);
    }
    REQUIRE_FALSE(bike.bikeDown());
    CHECK(bike.bikeSlide()==0.f);
    CHECK(steady>.93f);
    CHECK(steady<1.07f);

    for (int tick=0;tick<120 && !bike.riderFalls();++tick)
        steering_test::step(world,bike,{.steer=1.f,.handbrake=true,.keys=true});
    CHECK(bike.bikeDown());
    CHECK(bike.riderFalls());
}

TEST_CASE("supersport upshifts through six gears and sheds revs before taking up drive") {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle bike(world,gen::carSpec(gen::Model::SuperBike),{0,.25f,0},0.f);
    for (int tick=0;tick<60;++tick) steering_test::step(world,bike,{});

    int tick=0;
    float previous=0.f;
    const auto accelerate=[&] {
        steering_test::step(world,bike,{.throttle=1.f,.keys=true});
        ++tick;
    };
    accelerate();
    REQUIRE(bike.gear()==1);
    for (int gear=2;gear<=6;++gear) {
        CAPTURE(gear);
        while (bike.gear()==gear-1 && tick<1200) accelerate();
        REQUIRE(bike.gear()==gear);
        const float speed=bike.forwardSpeed(),rpm=bike.rpm(),time=tick*phys::World::kStep;
        for (int i=0;i<6;++i) accelerate(); // 100 ms covers the 80 ms torque cut.
        MESSAGE("gear ",gear," at ",time," s, ",speed*3.6f," km/h, rpm ",rpm," -> ",bike.rpm());
        CHECK(bike.gear()==gear);
        CHECK(speed>previous+6.f);
        CHECK(rpm-bike.rpm()>1200.f);
        CHECK(rpm-bike.rpm()<3200.f);
        CHECK(bike.bikeSlide()==0.f);
        previous=speed;
    }
}
