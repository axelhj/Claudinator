#include "vehicle_test.hpp"
#include "steering_scenarios.hpp"

#include <doctest.h>
#include <cmath>

TEST_CASE("motorcycle launches meter full throttle to avoid rear wheelspin") {
    for (const auto& spec : {gen::carSpec(gen::Model::CruiserBike), gen::carSpec(gen::Model::CafeBike),
                             gen::carSpec(gen::Model::CafeBike, gen::kCrimson), gen::carSpec(gen::Model::SuperBike)}) {
        for (const bool paved : {true, false}) {
            CAPTURE(spec.torqueNm); CAPTURE(paved);
            phys::World world;
            steering_test::runway(world);
            phys::Vehicle bike(world, spec, {0, .25f, 0}, 0.f);
            vehicle_test::run(world, bike, {}, 1.f);
            float peak = 0.f, mean = 0.f, slide = 0.f;
            for (int tick = 0; tick < 180; ++tick) {
                steering_test::step(world, bike, {.throttle=1.f, .keys=true, .asphalt=paved});
                if (paved && tick==59 && spec.maxRpm>12000) CHECK(bike.rpm()>4500.f);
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
                             Case{gen::Model::CafeBike,gen::kCrimson,280}, Case{gen::Model::SuperBike,{},320}}) {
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
        if (test.target==280) CHECK((hundred>=4.f && hundred<=4.5f));
        if (test.target==320) {
            CHECK(spec.mass==190.f);
            CHECK(spec.torqueNm*.9f*spec.maxRpm*glm::two_pi<float>()/60.f/745.699872f == doctest::Approx(160.f));
            CHECK((hundred>=2.8f && hundred<=3.25f));
        }
        CHECK(std::abs(kph-test.target)<3.f);
        CHECK(std::abs(kph-previous)<1.f);
        CHECK(bike.rpm()<.99f*spec.maxRpm);
        CHECK(bike.wheelsOnGround()==4);
        vehicle_test::run(world,bike,{},1);
        CHECK(bike.forwardSpeed()*3.6f<kph-5.f);
    }
}

TEST_CASE("motorcycle service brakes stop from 100 km/h on asphalt") {
    for (auto model : {gen::Model::CafeBike,gen::Model::CruiserBike,gen::Model::SuperBike}) {
        CAPTURE(model);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model),{0,.25f,0},0.f);
        steering_test::accelerate(world,bike,100.f/3.6f);
        const auto start=bike.position();
        for (int tick=0;tick<240 && bike.forwardSpeed()>.1f;++tick)
            steering_test::step(world,bike,{.keys=true,.brake=true});
        const float distance=glm::distance(start,bike.position());
        MESSAGE("100-0 km/h bike ",int(model)," distance ",distance," m, residual speed ",bike.forwardSpeed());
        CHECK(std::abs(bike.forwardSpeed())<.2f);
        CHECK_FALSE(bike.bikeDown());
        CHECK(distance>(model==gen::Model::SuperBike ? 20.f : 22.f));
        CHECK(distance<(model==gen::Model::SuperBike ? 23.f : 25.f));
    }
}

TEST_CASE("wheelie assist releases on a downhill landing below the takeoff angle") {
    for (auto model : {gen::Model::CafeBike,gen::Model::CruiserBike}) {
        CAPTURE(model);
        phys::World world;
        gen::CellColliders floor;
        floor.cell={0,0};
        floor.triangles={{-100,0,-200},{-100,0,9},{100,0,-200},
                         {100,0,-200},{-100,0,9},{100,0,9},
                         {-100,0,9},{-100,-135,909},{100,0,9},
                         {100,0,9},{-100,-135,909},{100,-135,909}};
        world.addStatic(floor);
        phys::Vehicle bike(world,gen::carSpec(model),{0,.25f,0},0.f);
        steering_test::accelerate(world,bike,0.f);
        for (int tick=0;tick<200;++tick) {
            steering_test::step(world,bike,{.throttle=tick<88 ? 1.f : 0.f,.keys=true,.pitch=phys::BikePitch::Lift});
            if (tick==87) REQUIRE(bike.body(1.f)[2].y>.75f);
        }
        CHECK(bike.body(1.f)[2].y<-.12f);
        CHECK(bike.wheelsOnGround()==4);
        CHECK(bike.load()==0.f);
    }
}

TEST_CASE("Up and brake hold a stoppie on real front contacts and lower the rear again") {
    for (auto model : {gen::Model::CafeBike,gen::Model::CruiserBike,gen::Model::SuperBike})
    for (int control=0; control<3; ++control) {
        CAPTURE(model); CAPTURE(control);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model),{0,.25f,0},0.f);
        steering_test::accelerate(world,bike,control==2 ? 15.f : 29.f);
        float highest=0.f;
        int lifted=0,airborne=0,last=0;
        for (int tick=0;tick<200;++tick) {
            const bool held=control!=1 || tick<35;
            steering_test::step(world,bike,{.throttle=control==0 ? -1.f : 0.f,.handbrake=control==1 && held,
                                           .keys=true,.brake=control==2,.pitch=phys::bikePitch(held,false)});
            const auto body=bike.body(1.f);
            const auto wheels=bike.wheels();
            const float front=(body*wheels[0][3]).y-bike.spec().wheelR;
            const float rear=(body*wheels[2][3]).y-bike.spec().wheelR;
            if (rear>.1f && front<.08f && bike.wheelsOnGround()==2) {
                ++lifted;
                last=tick;
            }
            highest=std::max(highest,rear);
            airborne+=bike.wheelsOnGround()==0;
        }
        MESSAGE("stoppie rear clearance ",highest,", lifted ",lifted,", last tick ",last,", airborne ",airborne);
        CHECK(highest>.22f);
        CHECK(highest<.78f);
        CHECK(lifted>10);
        CHECK(airborne==0);
        CHECK(last<(control==1 ? 80 : 110));
        CHECK_FALSE(bike.bikeDown());
        CHECK(bike.wheelsOnGround()==4);
        CHECK(std::abs(bike.body(1.f)[2].y)<.09f);
        if (control==1) CHECK(bike.forwardSpeed()>12.f);
        else CHECK(std::abs(bike.forwardSpeed())<.2f);
    }
}

TEST_CASE("a motorcycle needs both forward pressure and braking at speed for a stoppie") {
    for (int scenario=0;scenario<5;++scenario) {
        CAPTURE(scenario);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(gen::Model::SuperBike),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,scenario==0 ? 6.f : 39.f);
        if (scenario==4) bike.puncture(0);
        for (int tick=0;tick<120;++tick) {
            steering_test::step(world,bike,{.keys=true,.brake=scenario!=1,.pitch=phys::bikePitch(scenario!=2,scenario==3)});
            CHECK(bike.body(1.f)[2].y>-.17f);
        }
    }
}

TEST_CASE("coasting motorcycles reclaim grip with small bar angles at speed") {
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
            // The response fraction is unchanged as the rolling limit grows.
            CHECK(early>.45f*steady);
            CHECK(early<.8f*steady);
            CHECK(steady>1.17f);
            CHECK(steady<1.31f);
            CHECK(bike.bikeSlide()==0.f);
            CHECK(bar>0.f);
            if (speed>40.f) CHECK(glm::degrees(bar)<.65f*steady);
            CHECK(bike.wheelsOnGround()==4);
        }
    }
}

TEST_CASE("motorcycle rear breakaway persists after unlocking the brake and becomes a fall") {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle bike(world,gen::carSpec(gen::Model::CafeBike),{0,.25,0},0.f);
    steering_test::accelerate(world,bike,27.f);
    vehicle_test::run(world,bike,{.steer=1.f,.keys=true},1.5f);
    CHECK(bike.bikeSlide()==0.f);
    vehicle_test::run(world,bike,{.steer=1.f,.handbrake=true,.keys=true},.26f);
    vehicle_test::run(world,bike,{.keys=true},.45f);
    CHECK(bike.bikeSlide()>.7f);
    CHECK_FALSE(bike.riderFalls());
    CHECK(bike.grip(2)<.5f);
    CHECK(std::abs(glm::dot(bike.velocity(),glm::vec3(bike.body(1.f)[0])))>3.f);
    // The skid is still catchable here. Without a correction the rear
    // continues round and the bike must fall on its own.
    CHECK_FALSE(bike.bikeDown());
    for (int i=0; i<60 && !bike.bikeDown(); ++i) steering_test::step(world,bike,{.keys=true});
    CHECK(bike.bikeDown());
    vehicle_test::run(world,bike,{.keys=true,.brake=true},10.f);
    CHECK(bike.riderFalls());
    CHECK(glm::length(bike.velocity())<2.f);
    CHECK(bike.body(1.f)[1].y<.5f);
}

TEST_CASE("a broadside motorcycle rolls before separating the rider and stays down until remounted") {
    for (auto model:{gen::Model::CafeBike,gen::Model::CruiserBike})
    for (float speed:{8.6f,22.f,50.f}) for (int sign:{-1,1}) {
        CAPTURE(model); CAPTURE(sign); CAPTURE(speed);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model),{0,.25,0},0.f);
        vehicle_test::run(world,bike,{},1);
        auto slip=[&](float angle,float magnitude){
            const auto body=bike.body(1.f);
            const auto v=(glm::vec3(body[2])*std::cos(angle)+glm::vec3(body[0])*(sign*std::sin(angle)))*magnitude;
            world.bodies().SetLinearVelocity(bike.id(),phys::toJolt(v));
            steering_test::step(world,bike,{});
        };
        for (int i=0;i<8;++i) slip(.95f,4.f);
        REQUIRE_FALSE(bike.bikeDown());
        for (int i=0;i<20;++i) slip(.56f,22.f);
        REQUIRE_FALSE(bike.bikeDown());
        for (int i=0;i<12 && !bike.bikeDown();++i) slip(.82f,speed);
        REQUIRE(bike.bikeDown());
        CHECK_FALSE(bike.remount());
        CHECK_FALSE(bike.riderFalls());
        float lowest=1;
        int release=0;
        // Keep countersteering until settled. A high-speed crash may
        // still be sliding well after the rider has come off.
        for (int tick=1;tick<=1200;++tick) {
            steering_test::step(world,bike,{.throttle=1.f,.steer=float(-sign),.keys=true});
            const float up=bike.body(1.f)[1].y;
            lowest=std::min(lowest,up);
            if (tick==600 && glm::length(bike.velocity())>2.f) {
                MESSAGE("Still sliding at 10 s, ",glm::length(bike.velocity())," m/s");
                CHECK_FALSE(bike.remount());
            }
            if (!release && bike.riderFalls()) {
                release=tick;
                CHECK(up<.5f);
            }
        }
        MESSAGE("speed ",speed,", release tick ",release,", lowest up ",lowest,", settled up ",bike.body(1.f)[1].y);
        CHECK(release>=9);
        CHECK(release<60);
        CHECK(lowest<.2f);
        CHECK(bike.body(1.f)[1].y<.5f);
        CHECK(bike.wheelsOnGround()==0);
        REQUIRE(glm::length(bike.velocity())<.2f);
        REQUIRE(bike.remount());
        CHECK_FALSE(bike.bikeDown());
        CHECK_FALSE(bike.riderFalls());
        vehicle_test::run(world,bike,{.throttle=1.f},2);
        CHECK(bike.wheelsOnGround()==4);
        CHECK(bike.forwardSpeed()>4.f);
    }
}

TEST_CASE("full throttle in a sustained asphalt bend keeps rear grip through upshifts") {
    for (auto spec:{gen::carSpec(gen::Model::CafeBike,gen::kScarlet),gen::carSpec(gen::Model::CafeBike),
                   gen::carSpec(gen::Model::CruiserBike),gen::carSpec(gen::Model::SuperBike)}) {
        for (auto speed:{15.f,27.f,42.f}) for (auto dir:{1.f,-1.f}) {
            CAPTURE(spec.torqueNm); CAPTURE(speed); CAPTURE(dir);
            phys::World world;
            steering_test::runway(world);
            phys::Vehicle bike(world,spec,{0,.25,0},0.f);
            steering_test::accelerate(world,bike,speed);
            float peak=0.f,g=0.f;
            for (int tick=0;tick<360;++tick) {
                const auto before=bike.velocity();
                steering_test::step(world,bike,{.throttle=1.f,.steer=dir,.keys=true});
                peak=std::max(peak,bike.bikeSlide());
                if (tick>=90) {
                    const auto right=glm::vec3(bike.body(1.f)[0]);
                    g-=dir*glm::dot(bike.velocity()-before,right)/(9.81f*phys::World::kStep*270.f);
                }
            }
            CHECK(peak==0.f);
            CHECK_FALSE(bike.bikeDown());
            CHECK(g>.91f);
            CHECK(g<1.07f);
        }
    }
}

TEST_CASE("only timely countersteering catches the same rear brake skid") {
    for (auto model:{gen::Model::CafeBike,gen::Model::CruiserBike})
    for (float dir:{-1.f,1.f}) for (bool counter:{false,true}) {
        CAPTURE(model); CAPTURE(dir); CAPTURE(counter);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,27.f);
        vehicle_test::run(world,bike,{.steer=dir,.keys=true},1.5f);
        for (int i=0;i<5;++i) steering_test::step(world,bike,{.steer=dir,.handbrake=true,.keys=true});
        // The slower breakaway leaves more time to react to the same skid.
        vehicle_test::run(world,bike,{.keys=true},.26f);
        REQUIRE(bike.bikeSlide()>.8f);
        REQUIRE_FALSE(bike.bikeDown());
        float bar=0.f;
        for (int i=0;i<180;++i) {
            steering_test::step(world,bike,{.steer=counter && i<60 ? -dir : 0.f,.keys=true});
            bar=std::max(bar,-dir*glm::degrees(bike.steering()*phys::Vehicle::kMaxSteer));
        }
        if (counter) {
            CHECK(bar>10.f);
            CHECK(bike.bikeSlide()==0.f);
            CHECK_FALSE(bike.bikeDown());
            CHECK(std::abs(bike.steering())<.01f);
            CHECK(bike.forwardSpeed()>12.f);
        } else {
            CHECK(bar<.1f);
            CHECK(bike.bikeDown());
            CHECK(bike.riderFalls());
        }
    }
}

TEST_CASE("the asphalt cornering reserve does not protect a powered turn on loose ground") {
    for (auto model:{gen::Model::CafeBike,gen::Model::CruiserBike}) {
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model,gen::kScarlet),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,27.f);
        vehicle_test::run(world,bike,{.throttle=1.f,.steer=1.f,.keys=true,.asphalt=false},2.5f);
        CHECK(bike.bikeSlide()>.7f);
        CHECK(bike.bikeDown());
    }
}

TEST_CASE("paved motorcycle reversals tolerate a short brake tap without breaking away") {
    for (auto model:{gen::Model::CafeBike,gen::Model::CruiserBike,gen::Model::SuperBike})
    for (float speed:{12.f,20.f,27.f,42.f}) for (int n:{0,7,12}) {
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,speed);
        float peak=0.f;
        for (int i=0;i<330;++i) {
            const bool braking=i>=80 && i<80+n;
            const float dir=i<115 || i>=210 ? 1.f : -1.f;
            steering_test::step(world,bike,{.throttle=braking ? -1.f : i<140 ? 0.f : 1.f,.steer=dir,.keys=true});
            peak=std::max(peak,bike.bikeSlide());
            if (bike.bikeDown()) break;
        }
        CAPTURE(model); CAPTURE(speed); CAPTURE(n);
        CHECK_FALSE(bike.bikeDown());
        CHECK(peak<.5f);
    }
}
