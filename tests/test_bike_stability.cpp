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

TEST_CASE("high-speed bike reaches grip promptly and accelerates gently at steady lean") {
    struct Run { gen::Model model; glm::vec3 paint; float kmh; };
    for (const auto& test : {Run{gen::Model::CruiserBike,{},155},Run{gen::Model::CafeBike,{},155},
                             Run{gen::Model::CafeBike,gen::kCrimson,230},Run{gen::Model::SuperBike,{},130},
                             Run{gen::Model::SuperBike,{},200},Run{gen::Model::SuperBike,{},300}})
    for (float side : {-1.f,1.f}) {
        CAPTURE(test.model); CAPTURE(test.kmh); CAPTURE(side);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(test.model,test.paint),{0,.25f,0},0.f);
        steering_test::accelerate(world,bike,test.kmh/3.6f);
        const auto start=bike.position();
        float response=0,offset=0,speed=0,steady=0,load=0,spin=0;
        for (int tick=1;tick<=180;++tick) {
            const auto v=bike.velocity();
            steering_test::step(world,bike,{.throttle=1.f,.steer=side,.keys=true});
            const auto right=glm::vec3(bike.body(1.f)[0]);
            const float g=-side*glm::dot(bike.velocity()-v,right)/(9.81f*phys::World::kStep);
            if (!response && g>.9f) response=tick*phys::World::kStep;
            if (tick==60) {
                offset=side*(start.x-bike.position().x);
                speed=bike.forwardSpeed()*3.6f;
            }
            if (tick>60) {
                steady+=g/120.f;
                load+=bike.load()/120.f;
            }
            spin=std::max(spin,bike.bikeWheelspin());
        }
        MESSAGE(test.kmh," km/h, time to 0.9 g ",response," s, offset and speed after 1 s ",
                offset," m and ",speed," km/h, steady ",steady," g, load ",load,", peak spin ",spin);
        const bool sport=test.model==gen::Model::SuperBike;
        CHECK(response>.2f);
        CHECK(response<(sport ? .5f : .65f));
        CHECK(offset>(sport ? 3.1f : 2.6f));
        CHECK(steady>(sport ? 1.02f : .96f));
        CHECK(steady<1.08f);
        CHECK(std::abs(steady-side*std::tan(bike.renderSway().y))<.03f);
        CHECK(load>.03f);
        CHECK(load<.92f);
        CHECK(spin<.6f);
        CHECK_FALSE(bike.bikeDown());
        CHECK(bike.bikeSlide()==0.f);
        // Exclude the entry and check both seconds at steady lean. At
        // 300 km/h drag leaves very little reserve, even in sixth gear.
        const float gain=bike.forwardSpeed()*3.6f-speed;
        MESSAGE("gain in the next 2 s ",gain," km/h");
        CHECK(gain>.1f);
        CHECK(gain<5.f);
        if (sport && test.kmh<300) CHECK(gain>2.f);
        if (test.kmh==300) CHECK(std::abs(bike.forwardSpeed()*3.6f-test.kmh)<2.f);
        for (int tick=0;tick<30;++tick)
            steering_test::step(world,bike,{.steer=side,.keys=true});
        CHECK(bike.load()==0.f);
        CHECK(bike.forwardSpeed()*3.6f<speed+gain);
    }
}

TEST_CASE("keyboard taps remain precise before a motorcycle banks into a held turn") {
    for (auto model : {gen::Model::SuperBike,gen::Model::CafeBike,gen::Model::CruiserBike})
    for (int ticks : {6,9}) {
        CAPTURE(model); CAPTURE(ticks);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,(model==gen::Model::SuperBike ? 200.f : 130.f)/3.6f);
        const auto start=bike.position();
        float lean=0;
        for (int tick=0; tick<60; ++tick) {
            steering_test::step(world,bike,{.throttle=1.f,.steer=tick<ticks ? 1.f : 0.f,.keys=true});
            lean=std::max(lean,glm::degrees(bike.renderSway().y));
        }
        const float delta=start.x-bike.position().x;
        CHECK(delta>.06f);
        CHECK(delta<(ticks==6 ? .23f : .34f));
        CHECK(lean<13.f);
        CHECK(bike.bikeSlide()==0.f);
    }
}

TEST_CASE("reversing a committed turn crosses upright quickly and keeps equal cornering limits") {
    for (auto model : {gen::Model::SuperBike,gen::Model::CafeBike,gen::Model::CruiserBike})
    for (float side : {1.f,-1.f}) for (int gap : {0,3}) {
        CAPTURE(model); CAPTURE(side); CAPTURE(gap);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,(model==gen::Model::SuperBike ? 200.f : 130.f)/3.6f);
        const auto step=[&](float steer) {
            const auto v=bike.velocity();
            steering_test::step(world,bike,{.throttle=1.f,.steer=steer,.keys=true});
            return -side*glm::dot(bike.velocity()-v,glm::vec3(bike.body(1.f)[0]))/(9.81f*phys::World::kStep);
        };
        // Exactly 0.4 s, including the case where the player releases A
        // a few frames before pressing D.
        for (int i=0;i<24;++i) step(side);
        CHECK(side*bike.renderSway().y>.6f);
        for (int i=0;i<gap;++i) step(0.f);
        int reversed=0;
        float first=0,second=0;
        for (int i=1;i<=60;++i) {
            const float g=step(-side);
            if (!reversed && g<-.9f) reversed=i;
            if (i>45) first-=g/15.f;
        }
        for (int i=1;i<=60;++i) {
            const float g=step(side);
            if (i>45) second+=g/15.f;
        }
        CHECK(reversed>=4);
        CHECK(reversed<=15);
        CHECK(first>.93f);
        CHECK(first<1.08f);
        CHECK(std::abs(first-second)<.04f);
        CHECK(bike.bikeSlide()==0.f);
        CHECK_FALSE(bike.bikeDown());
    }
}

TEST_CASE("slow manoeuvres use bar lock and stay upright before banking at road speed") {
    for (float kmh : {5.f,10.f,15.f,20.f,30.f,35.f}) {
        CAPTURE(kmh); phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(gen::Model::SuperBike),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,kmh/3.6f);
        for (int tick=0;tick<60;++tick) {
            const float power=std::clamp(.05f+1.3f*(kmh/3.6f-bike.forwardSpeed()),0.f,.5f);
            steering_test::step(world,bike,{.throttle=power,.steer=1.f,.keys=true});
        }
        const float bars=glm::degrees(bike.steering()*phys::Vehicle::kMaxSteer);
        const float lean=glm::degrees(bike.renderSway().y);
        CHECK(std::abs(bike.forwardSpeed()*3.6f-kmh)<2.f);
        if (kmh<=20.f) {
            CHECK(bars>22.f);
            CHECK(lean<(kmh<=15.f ? 3.f : 10.f));
        } else {
            CHECK(bars<14.f);
            CHECK(lean>40.f);
        }
        CHECK(bike.bikeSlide()==0.f);
    }
}

TEST_CASE("feathering the supersport holds a wheelie through shifts until the throttle stays off") {
    for (float kmh : {0.f,50.f,95.f,175.f,249.f}) {
        CAPTURE(kmh); phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(gen::Model::SuperBike),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,kmh/3.6f);
        int balanced=0,airborne=0;
        for (int tick=0; tick<360; ++tick) {
            const bool trim=tick>=75 && (tick-75)%36<11;
            steering_test::step(world,bike,{.throttle=trim ? 0.f : 1.f,.keys=true,.pitch=phys::BikePitch::Lift});
            const auto body=bike.body(1.f);
            if (trim) CHECK(bike.load()>0.f);
            if (bike.wheelie()) for (float a:{0.f,.5f,1.f}) CHECK(bike.riderShift(a).y>=0.f);
            if (tick>=90) CHECK(body[2].y<.85f);
            const auto wheels=bike.wheels();
            const auto front=(body*wheels[0][3]).y-bike.spec().wheelR;
            const auto rear=(body*wheels[2][3]).y-bike.spec().wheelR;
            if (tick>=60 && bike.wheelsOnGround()==2 && front>.2f && rear<.08f) ++balanced;
            airborne+=bike.wheelsOnGround()==0;
        }
        CHECK(balanced==300);
        CHECK(airborne==0);
        CHECK(bike.gear()>=(kmh>0.f ? 3 : 2));
        CHECK(bike.forwardSpeed()>(kmh>0.f ? 44.f : 38.f));
        for (int tick=0;tick<90;++tick) {
            const bool raised=bike.wheelsOnGround()==2;
            steering_test::step(world,bike,{.keys=true,.pitch=phys::BikePitch::Lift});
            if (raised) CHECK(bike.load()>0.f);
            else CHECK(bike.load()==0.f);
        }
        CHECK(bike.load()==0.f);
        CHECK(bike.wheelsOnGround()==4);
        CHECK(std::abs(bike.body(1.f)[2].y)<.09f);
        CHECK_FALSE(bike.bikeDown());
    }
}

TEST_CASE("full power pitches the supersport past balance and a throttle tap buys time") {
    for (float kmh : {0.f,50.f,95.f,175.f,249.f}) for (bool tap : {false,true}) {
        CAPTURE(kmh); CAPTURE(tap);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(gen::Model::SuperBike),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,kmh/3.6f);
        int ticks=0;
        while (!bike.bikeDown() && ticks<210) {
            const bool trim=tap && ticks>=80 && ticks<95;
            steering_test::step(world,bike,{.throttle=trim ? 0.f : 1.f,.keys=true,.pitch=phys::BikePitch::Lift});
            ++ticks;
        }
        REQUIRE(bike.bikeDown());
        CHECK(ticks>(tap ? 140 : 98));
        CHECK(ticks<(tap ? 190 : 130));
        CHECK(bike.body(1.f)[2].y>.94f);
        for (int i=0;i<15;++i) steering_test::step(world,bike,{});
        CHECK(bike.riderFalls());
    }
}

TEST_CASE("either wheelie control brings the front down at the same rate and only hard braking rebounds") {
    enum class Input { ReleaseArrow, ReleaseThrottle, Brake };
    struct Landing { Input action; int earliest, latest; };
    for (auto test : {Landing{Input::ReleaseArrow,45,60},Landing{Input::ReleaseThrottle,45,60},
                      Landing{Input::Brake,25,40}}) {
        CAPTURE(test.action);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(gen::Model::SuperBike),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,0.f);
        int touch=0;
        float hop=0.f;
        for (int i=0;i<205;++i) {
            const bool releaseArrow=i>=88 && test.action==Input::ReleaseArrow;
            const bool brake=i>=88 && test.action==Input::Brake;
            const float throttle=i<88 || releaseArrow ? 1.f : brake ? -1.f : 0.f;
            steering_test::step(world,bike,{.throttle=throttle,.keys=true,.pitch=phys::bikePitch(false,!releaseArrow)});
            REQUIRE(bike.wheelsOnGround()>0);
            if (i==87) REQUIRE(bike.body(1.f)[2].y>.80f);
            if (i>=88 && !touch && bike.wheelsOnGround()==4) touch=i-87;
            if (touch && bike.wheelsOnGround()==2)
                hop=std::max(hop,(bike.body(1.f)*bike.wheels()[0][3]).y-bike.spec().wheelR);
        }
        CHECK(touch>test.earliest);
        CHECK(touch<test.latest);
        if (test.action==Input::Brake) CHECK(hop>.01f);
        else CHECK(hop==0.f);
        CHECK(hop<.09f);
        CHECK(bike.wheelsOnGround()==4);
    }
}

TEST_CASE("a locked rear takes time to swing round but still brings the bike down") {
    for (auto model : {gen::Model::SuperBike,gen::Model::CafeBike,gen::Model::CruiserBike}) {
        CAPTURE(model);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,97.f/3.6f);
        for (int i=0;i<90;++i) steering_test::step(world,bike,{.steer=1.f,.keys=true});
        int ticks=0;
        while (!bike.bikeDown() && ticks<90) {
            steering_test::step(world,bike,{.steer=1.f,.handbrake=true,.keys=true});
            if (++ticks==17) {
                const auto side=glm::vec3(bike.body(1.f)[0]);
                const auto slip=glm::degrees(std::atan2(glm::dot(bike.velocity(),side),bike.forwardSpeed()));
                CHECK(std::abs(slip)>4.f);
                CHECK(std::abs(slip)<13.f);
            }
        }
        CHECK(bike.bikeDown());
        CHECK(ticks>=45);
        CHECK(ticks<75);
    }
}

TEST_CASE("a fallen motorcycle runs out of slide distance even on a frictionless surface") {
    for (float speed : {50.f,85.f}) for (float friction : {0.f,.8f,1.5f}) {
        CAPTURE(speed); CAPTURE(friction);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(gen::Model::SuperBike),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,0.f);
        auto& bodies=world.bodies();
        bodies.SetFriction(bike.id(),friction);
        for (int i=0;i<10 && !bike.bikeDown();++i) {
            const auto body=bike.body(1.f);
            const auto axis=glm::vec3(body[2])*std::cos(.84f)+glm::vec3(body[0])*std::sin(.84f);
            bodies.SetLinearVelocity(bike.id(),phys::toJolt(axis*speed));
            steering_test::step(world,bike,{});
        }
        REQUIRE(bike.bikeDown());
        float path=0;
        for (int i=0;i<240;++i) {
            const auto before=bike.position();
            steering_test::step(world,bike,{});
            const auto move=bike.position()-before;
            path+=glm::length(glm::vec2(move.x,move.z));
        }
        CAPTURE(path);
        CHECK(path>25.f);
        CHECK(path<33.f);
        CHECK(glm::length(bike.velocity())<.2f);
        CHECK(bike.riderFalls());
    }
}

TEST_CASE("a bike tumbling through the air keeps its forward momentum") {
    phys::World world;
    steering_test::runway(world);
    const auto sideways=JPH::Quat::sRotation(JPH::Vec3::sAxisZ(),1.5f);
    phys::Vehicle bike(world,gen::carSpec(gen::Model::SuperBike),{0,30,0},sideways);
    world.bodies().SetLinearVelocity(bike.id(),JPH::Vec3(0,0,50));
    for (int i=0;i<60;++i) steering_test::step(world,bike,{});
    REQUIRE(bike.bikeDown());
    CHECK(bike.position().z>49.f);
    CHECK(bike.velocity().z>49.f);
    CHECK(bike.velocity().y<-9.f);
}
