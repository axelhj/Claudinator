#include "steering_scenarios.hpp"
#include "bike_corner.hpp"

static void clutchLaunch(const gen::CarSpec& spec) {
    CAPTURE(spec.maxRpm);
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle bike(world,spec,{0,.25f,0},0.f);
    const auto step=[&](phys::DriveInput in) { steering_test::step(world,bike,in); };
    for (int tick=0;tick<60;++tick) step({});
    for (bool space : {false,true}) {
        CAPTURE(space);
        const float idle=bike.rpm();
        step({.throttle=1.f,.keys=true});
        CHECK(bike.load()>.99f);
        CHECK(bike.rpm()>idle+100.f);
        for (int tick=1;tick<12;++tick) step({.throttle=1.f,.keys=true});
        CHECK(bike.rpm()>3700.f);
        CHECK(bike.rpm()<4450.f);
        CHECK(bike.forwardSpeed()>.2f);
        for (int i=0;i<60 && bike.forwardSpeed()<20.f/3.6f;++i) step({.throttle=1.f,.keys=true});
        REQUIRE(bike.forwardSpeed()>=20.f/3.6f);
        const auto start=bike.position();
        int stopped=0;
        for (int tick=1;tick<=60;++tick) {
            step({.throttle=space ? 0.f : -1.f,.handbrake=space,.keys=true});
            if (!stopped && bike.forwardSpeed()<.1f) stopped=tick;
            CHECK(bike.forwardSpeed()>-.1f);
        }
        MESSAGE("20 km/h stop, handbrake=",space,": ",stopped*phys::World::kStep,
                " s, ",glm::distance(bike.position(),start)," m");
        CHECK(stopped>0);
        CHECK(stopped<=26);
        CHECK(glm::distance(bike.position(),start)<1.3f);
        CHECK(bike.rpm()<1250.f);
        CHECK_FALSE(bike.bikeDown());
    }
    step({});
    for (int tick=0;tick<20;++tick) step({.throttle=-1.f,.keys=true});
    CHECK(bike.forwardSpeed()<-.2f);
    CHECK(bike.pushingBike());
    CHECK(bike.gear()==0);
    CHECK(bike.load()==0.f);
}

TEST_CASE("sport bikes open the throttle immediately and bring the clutch in near 4000 rpm") {
    clutchLaunch(gen::carSpec(gen::Model::SuperBike));
    clutchLaunch(gen::carSpec(gen::Model::CafeBike,gen::kScarlet));
    clutchLaunch(gen::carSpec(gen::Model::CafeBike,gen::kCrimson));
}

TEST_CASE("wheelie starts scale with rated power per kilogram and stay balanced past the limit") {
    const auto check=[](const gen::CarSpec& spec,float kmh,bool allowed) {
        CAPTURE(spec.model); CAPTURE(spec.maxRpm); CAPTURE(kmh);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,spec,{0,.25,0},0.f);
        const float speed=kmh/3.6f;
        steering_test::accelerate(world,bike,speed);
        const auto forward=glm::vec3(bike.body(1.f)[2]);
        world.bodies().SetLinearVelocity(bike.id(),phys::toJolt(forward*speed));
        REQUIRE(bike.forwardSpeed()==doctest::Approx(speed));
        int lifted=0;
        float peak=0.f;
        for (int tick=0;tick<115;++tick) {
            const auto pitch=tick<40 ? phys::BikePitch::Lift : phys::BikePitch::Neutral;
            steering_test::step(world,bike,{.throttle=1.f,.keys=true,.pitch=pitch});
            const auto body=bike.body(1.f);
            const auto wheels=bike.wheels();
            const auto front=(body*wheels[0][3]).y-spec.wheelR;
            const auto rear=(body*wheels[2][3]).y-spec.wheelR;
            peak=std::max(peak,front);
            if (front>.2f && rear<.08f && bike.wheelsOnGround()==2) ++lifted;
            REQUIRE_FALSE(bike.bikeDown());
            REQUIRE(bike.wheelsOnGround()>0);
        }
        MESSAGE(kmh," km/h, ",lifted," ticks on rear, peak front clearance ",peak," m");
        if (allowed) CHECK(lifted>=15);
        else CHECK(peak<.08f);
        CHECK(bike.wheelsOnGround()==4);
        CHECK(std::abs(bike.body(1.f)[2].y)<.09f);
    };
    for (auto spec : {gen::carSpec(gen::Model::CruiserBike),gen::carSpec(gen::Model::CafeBike),
                      gen::carSpec(gen::Model::CafeBike,gen::kScarlet),gen::carSpec(gen::Model::SuperBike)}) {
        const float limit=spec.model==gen::Model::SuperBike ? 250.f : 100.f;
        for (float kmh : {35.f,75.f,limit*.9f,limit}) check(spec,kmh,true);
        check(spec,limit+1.f,false);
    }
    auto trim=gen::carSpec(gen::Model::SuperBike);
    trim.torqueNm*=.81f; // 509 W/kg, between the factory models.
    check(trim,170.f,true);
    check(trim,175.f,false);
}

TEST_CASE("twin motorcycles pull through each ratio with a clean drop in engine speed") {
    struct Run { gen::Model model; glm::vec3 paint; int gears; float hundred; };
    for (const auto& test : {Run{gen::Model::CruiserBike,{},4,5.8f},
                             Run{gen::Model::CafeBike,{},5,4.6f},
                             Run{gen::Model::CafeBike,gen::kScarlet,6,4.2f},
                             Run{gen::Model::CafeBike,gen::kCrimson,6,4.2f}}) {
        CAPTURE(test.gears);
        phys::World world;
        steering_test::runway(world);
        const auto spec=gen::carSpec(test.model,test.paint);
        phys::Vehicle bike(world,spec,{0,.25f,0},0.f);
        for (int i=0;i<60;++i) steering_test::step(world,bike,{});
        float hundred=0,shiftRpm=0,minRpm=0,peakSpin=0;
        int gear=0,shift=0,trough=0;
        for (int tick=1;tick<=1500;++tick) {
            steering_test::step(world,bike,{.throttle=1.f,.keys=true});
            if (!hundred && bike.forwardSpeed()*3.6f>=100.f) hundred=tick*phys::World::kStep;
            if (gear!=bike.gear()) {
                REQUIRE(bike.gear()==gear+1);
                gear=bike.gear();
                shiftRpm=minRpm=bike.rpm();
                shift=trough=tick;
            }
            if (gear<2) continue;
            peakSpin=std::max(peakSpin,bike.rearWheelspin());
            if (bike.rpm()<minRpm) minRpm=bike.rpm(),trough=tick;
            if (tick-shift==30) {
                CAPTURE(gear);
                const auto elapsed=(trough-shift)*phys::World::kStep;
                MESSAGE("gear ",gear,", rpm ",shiftRpm," to ",minRpm," after ",elapsed," s");
                CHECK(elapsed>.06f);
                CHECK(elapsed<(test.gears==6 ? .14f : .2f));
                CHECK(shiftRpm-minRpm>.1f*spec.maxRpm);
                CHECK(minRpm>.63f*shiftRpm);
                CHECK(bike.rpm()>minRpm);
            }
        }
        CHECK(gear==test.gears);
        CHECK(std::abs(hundred-test.hundred)<.25f);
        CHECK(peakSpin<.5f);
        CHECK_FALSE(bike.bikeDown());
    }
}

TEST_CASE("loose ground launches pull through second gear without a burst of wheelspin") {
    for (const auto& spec : {gen::carSpec(gen::Model::CruiserBike),gen::carSpec(gen::Model::CafeBike),
                             gen::carSpec(gen::Model::CafeBike,gen::kCrimson),gen::carSpec(gen::Model::SuperBike)}) {
        CAPTURE(spec.model); CAPTURE(spec.maxRpm);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,spec,{0,.25,0},0.f);
        steering_test::accelerate(world,bike,0.f);
        float spin=0.f;
        int gears=0;
        for (int tick=1;tick<=720 && !bike.bikeDown();++tick) {
            steering_test::step(world,bike,{.throttle=1.f,.keys=true,.asphalt=false});
            if (tick==180) CHECK(bike.forwardSpeed()>10.f);
            if (tick==300) CHECK(bike.forwardSpeed()>17.f);
            spin=std::max(spin,bike.rearWheelspin());
            gears=std::max(gears,bike.gear());
        }
        CHECK_FALSE(bike.bikeDown());
        CHECK(gears>=2);
        CHECK(spin<1.5f);
    }
}

TEST_CASE("a wheelie can be caught by reapplying Down just like reapplying W") {
    for (float kmh:{45.f,180.f,245.f}) {
        CAPTURE(kmh);
        const auto ride=[&](bool arrow) {
            phys::World w;
            steering_test::runway(w);
            phys::Vehicle bike(w,gen::carSpec(gen::Model::SuperBike),{0,.25,0},0.f);
            steering_test::accelerate(w,bike,kmh/3.6f);
            float high=0.f,low=1.f;
            for (int i=0;i<128;++i) {
                const bool trim=i>=75 && i<90;
                const auto pitch=trim && arrow ? phys::BikePitch::Neutral : phys::BikePitch::Lift;
                steering_test::step(w,bike,{.throttle=trim && !arrow ? 0.f : 1.f,.keys=true,.pitch=pitch});
                REQUIRE_FALSE(bike.bikeDown());
                if (i>=60) REQUIRE(bike.wheelsOnGround()==2);
                const float nose=bike.body(1.f)[2].y;
                if (i==74) high=nose;
                if (i>=75) low=std::min(low,nose);
            }
            const float caught=bike.body(1.f)[2].y;
            MESSAGE("caught ",kmh," arrow ",arrow," low ",low," diff ",caught-low," speed ",bike.forwardSpeed());
            CHECK(high-low>.09f);
            CHECK(caught-low>.09f);
            return glm::vec2(caught,bike.forwardSpeed());
        };
        const auto arrow=ride(true),throttle=ride(false);
        CHECK(glm::distance(arrow,throttle)<.015f);
    }
}

TEST_CASE("hard braking carries the engine note down through the road gears") {
    using M=gen::Model;
    for (auto model:{M::SuperBike,M::CafeBike,M::CruiserBike,M::Saetta,M::Sedan}) {
        CAPTURE(model);
        const auto spec=gen::carSpec(model);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle car(world,spec,{0,.25,0},0.f);
        const float initial=model==M::SuperBike || model==M::Saetta ? 180.f : 110.f;
        steering_test::accelerate(world,car,initial/3.6f);
        const auto start=car.position();
        const auto peak=car.rpm();
        const int gear=car.gear();
        int lowest=gear;
        float mid=0.f,low=0.f;
        for (int tick=0;tick<420 && car.forwardSpeed()>.2f;++tick) {
            steering_test::step(world,car,{.throttle=-1.f,.keys=true});
            if (car.gear()>0) lowest=std::min(lowest,car.gear());
            if (!mid && car.forwardSpeed()*3.6f<initial*.62f) mid=car.rpm();
            if (!low && car.forwardSpeed()*3.6f<initial*.22f) low=car.rpm();
        }
        MESSAGE(initial," km/h braking RPM ",peak," to ",mid," to ",low,
                ", gears ",gear," to ",lowest,", stop distance ",glm::distance(start,car.position())," m");
        CHECK(mid<.86f*peak);
        CHECK(mid>.38f*peak);
        CHECK(low<.69f*peak);
        CHECK(lowest<gear);
        CHECK(car.forwardSpeed()<.2f);
        CHECK_FALSE(car.bikeDown());
        if (model==M::SuperBike) CHECK(glm::distance(start,car.position())<70.f);
    }
}

TEST_CASE("powered motorcycle turns meter drive relative to model, speed and road surface") {
    for (auto model:{gen::Model::SuperBike,gen::Model::CruiserBike,gen::Model::CafeBike})
    for (float speed:{3.f,6.f,12.f,25.f,40.f,67.f})
    for (bool keys:{false,true}) for (bool paved:{false,true}) {
        const auto spec=gen::carSpec(model);
        const float grip=paved ? phys::kBikeAsphalt : phys::kBikeLoose;
        const auto at=[&](float lateral) {
            return phys::poweredCorner({.throttle=1.f,.steer=1.f,.keys=keys,.asphalt=paved},spec,speed,lateral,grip);
        };
        CAPTURE(model);
        CAPTURE(speed);
        CAPTURE(keys);
        CAPTURE(paved);
        const auto max=at(0.f).maximum;
        CHECK(max>0.f);
        CHECK(max<=.60f*grip+.0001f);
        if (keys && speed>10.f) CHECK(max==doctest::Approx(.6f*grip));
        CHECK(at(max*.50f).taper==0.f);
        CHECK(at(max*.75f).taper<1.f);
        CHECK(at(max).taper==1.f);
        CHECK(at(max).drive+max/grip==doctest::Approx(1.f));
        CHECK(at(max).request==doctest::Approx(1.f));
        CHECK(at(max).drive<=at(max*.5f).drive);
    }
}

namespace {
glm::vec2 bankedDrive(gen::CarSpec spec,float speed,float steer,bool paved) {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle bike(world,spec,{0,.25f,0},0.f);
    steering_test::accelerate(world,bike,speed);
    float start=0,load=0;
    for (int i=0;i<150;++i) {
        steering_test::step(world,bike,{.throttle=1.f,.steer=steer,.keys=true,.asphalt=paved});
        if (i==29) start=bike.forwardSpeed();
        if (i>=30) load+=bike.load()/120.f;
        REQUIRE_FALSE(bike.bikeDown());
        REQUIRE(bike.bikeSlide()==0.f);
    }
    return {load,(bike.forwardSpeed()-start)*3.6f};
}
}

TEST_CASE("a superbike can use straight line power through half lock and still pull at full lock") {
    const auto spec=gen::carSpec(gen::Model::SuperBike);
    for (float kmh:{135.f,200.f}) for (float side:{-1.f,1.f}) {
        CAPTURE(kmh);
        CAPTURE(side);
        const auto run=[&](float steering) { return bankedDrive(spec,kmh/3.6f,steering*side,true); };
        const auto straight=run(0),half=run(.5f),threeQuarter=run(.75f),full=run(1.f);
        // In the lower gear the engine can exhaust the remaining grip
        // even at half lock. Keep full power when both requests fit.
        if (kmh==200.f) {
            CHECK(half.x>.99f);
            CHECK(half.y>straight.y-.8f);
        } else {
            CHECK(half.x>.75f);
            CHECK(half.x<.95f);
            CHECK(half.y>.75f*straight.y);
        }
        CHECK(threeQuarter.x<half.x-.10f);
        CHECK(threeQuarter.x>full.x+.10f);
        MESSAGE(kmh," km/h: straight gain ",straight.y,", full lock ",full.y);
        CHECK(full.y>.32f*straight.y);
        CHECK(full.y<.48f*straight.y);
        CHECK(full.y<threeQuarter.y);
    }
}

TEST_CASE("an upshift on gravel at half of available lock leaves enough grip to turn") {
    for (auto spec:{gen::carSpec(gen::Model::CafeBike,gen::kScarlet),gen::carSpec(gen::Model::SuperBike),
                    gen::carSpec(gen::Model::CruiserBike)}) {
        const auto half=bankedDrive(spec,27.f,.33f,false);
        CHECK(half.y>5.f);
    }
}

TEST_CASE("rolling off progressively spends the drive reserve above half lock on either surface") {
    for (bool paved:{true,false}) for (float sign:{1.f,-1.f}) {
        const float grip=paved ? phys::kBikeAsphalt : phys::kBikeLoose;
        const auto turn=[&](float steer,float gas,bool brake=false) {
            const phys::DriveInput in{.throttle=gas,.steer=sign*steer,.keys=true,.asphalt=paved};
            return sign*phys::bikeCornerInput(in,in.steer,1.f,1.f,brake);
        };
        CHECK(turn(.25f,0.f)==turn(.25f,1.f));
        const float on=turn(1.f,1.f),off=turn(1.f,0.f);
        CHECK(on==doctest::Approx(.60f*grip));
        CHECK(off>on*1.17f);
        CHECK(off<grip);
        CHECK(turn(1.f,.5f)==doctest::Approx(.5f*(on+off)));
        const float braking=turn(1.f,0.f,true);
        CHECK(braking==doctest::Approx(.40f*grip));
        CHECK(turn(.75f,0.f)>turn(.75f,1.f));
        const auto spec=gen::carSpec(gen::Model::CafeBike);
        for (float lateral:{braking,on,off}) {
            const float bars=std::atan(lateral*9.81f*spec.wheelbase/400.f)/phys::Vehicle::kMaxSteer;
            const float brake=phys::bikeCornerBrake({.asphalt=paved},spec,20.f,sign*bars);
            CHECK(brake+lateral==doctest::Approx(grip));
        }
    }
}

TEST_CASE("throttle and service brakes ease a held bend and give the line back on release") {
    for (auto model:{gen::Model::SuperBike,gen::Model::CafeBike,gen::Model::CruiserBike})
    for (float side:{-1.f,1.f}) for (float steer:{.5f,1.f}) {
        CAPTURE(model); CAPTURE(side); CAPTURE(steer);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model,gen::kScarlet),{0,.25,0},0.f);
        const float speed=model==gen::Model::SuperBike ? 200.f : 135.f;
        steering_test::accelerate(world,bike,speed/3.6f);
        const auto run=[&](float throttle,int ticks) {
            float measured=0,slide=0;
            for (int i=0;i<ticks;++i) {
                const auto before=bike.velocity();
                steering_test::step(world,bike,{.throttle=throttle,.steer=side*steer,.keys=true});
                if (i>=ticks-12) measured-=side*glm::dot(bike.velocity()-before,glm::vec3(bike.body(1.f)[0]))
                                             /(12.f*9.81f*phys::World::kStep);
                slide=std::max(slide,bike.bikeSlide());
            }
            CHECK(slide==0.f);
            REQUIRE_FALSE(bike.bikeDown());
            return measured;
        };
        const float open=run(1.f,72),partial=run(.5f,42),closed=run(0.f,72),again=run(1.f,90);
        const float coast=run(0.f,90),start=bike.forwardSpeed(),braking=run(-1.f,36);
        const float loss=start-bike.forwardSpeed();
        const float released=run(0.f,90);
        CAPTURE(open); CAPTURE(partial); CAPTURE(closed); CAPTURE(braking); CAPTURE(loss); CAPTURE(released);
        CHECK(std::abs(again-open)<.045f);
        CHECK(std::abs(coast-closed)<.045f);
        CHECK(std::abs(released-closed)<.045f);
        CHECK(loss>4.f);
        if (steer==1.f) {
            CHECK(partial>open+.07f);
            CHECK(closed>partial+.07f);
            CHECK(std::abs(braking-.4f*phys::kBikeAsphalt)<.035f);
            CHECK(loss<6.f);
        } else {
            CHECK(std::abs(closed-open)<.04f);
            CHECK(std::abs(braking-open)<.045f);
        }
    }
}

TEST_CASE("a sustained keyboard turn keeps drive and tightens promptly on throttle release") {
    for (auto model:{gen::Model::SuperBike,gen::Model::CafeBike,gen::Model::CruiserBike})
    for (float side:{-1.f,1.f}) {
        CAPTURE(model); CAPTURE(side);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model,gen::kScarlet),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,60.f/3.6f);
        const auto step=[&](float gas) {
            const auto v=bike.velocity();
            steering_test::step(world,bike,{.throttle=gas,.steer=side,.keys=true});
            REQUIRE_FALSE(bike.bikeDown());
            REQUIRE(bike.bikeSlide()==0.f);
            return -side*glm::dot(bike.velocity()-v,glm::vec3(bike.body(1.f)[0]))/(9.81f*phys::World::kStep);
        };
        for (int i=0;i<36;++i) step(1.f);
        const auto speed=bike.forwardSpeed();
        float powered=0,coasting=0;
        for (int i=0;i<20;++i) powered+=step(1.f)/20.f;
        const auto gain=bike.forwardSpeed()-speed;
        for (int i=0;i<12;++i) step(0.f);
        for (int i=0;i<6;++i) coasting+=step(0.f)/6.f;
        CAPTURE(gain); CAPTURE(powered); CAPTURE(coasting);
        CHECK(gain>.22f);
        CHECK(std::abs(powered-.6f*phys::kBikeAsphalt)<.04f);
        CHECK(coasting>1.17f*powered);
        CHECK(coasting<1.32f);
    }
}
