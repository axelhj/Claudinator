#include "steering_scenarios.hpp"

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
    // A new S press from a standstill still selects reverse.
    step({});
    for (int tick=0;tick<20;++tick) step({.throttle=-1.f,.keys=true});
    CHECK(bike.forwardSpeed()<-.2f);
}

TEST_CASE("sport bikes open the throttle immediately and bring the clutch in near 4000 rpm") {
    clutchLaunch(gen::carSpec(gen::Model::SuperBike));
    clutchLaunch(gen::carSpec(gen::Model::CafeBike,gen::kScarlet));
    clutchLaunch(gen::carSpec(gen::Model::CafeBike,gen::kCrimson));
}
