#include "vehicle_test.hpp"
#include "fx/particles.hpp"
#include "fx/volume.hpp"
#include <doctest.h>

using fx::Kind;

TEST_CASE("tyres: a locked axle lays stationary rubber and rising smoke, rolling freely does not") {
    phys::World world;
    vehicle_test::floor(world);
    phys::Vehicle car(world,gen::carSpec(gen::Model::Sedan),{0,.3,0},0.f);
    vehicle_test::run(world,car,{},1.f);
    vehicle_test::run(world,car,{1.f},4.f);
    REQUIRE(car.forwardSpeed()>10.f);
    fx::Particles effects;
    const auto step=[&](phys::DriveInput input) {
        car.drive(input,phys::World::kStep);
        world.step();
        car.afterStep(&effects);
        effects.update({},{},phys::World::kStep);
    };
    for (int i=0;i<30;++i) step({});
    CHECK(effects.all().empty());
    SUBCASE("handbrake on dry pavement") {
        for (int i=0;i<35;++i) step({.handbrake=true});
        const auto mark=std::find_if(effects.all().begin(),effects.all().end(),[](auto p){return p.kind==Kind::Skid;});
        REQUIRE(mark!=effects.all().end());
        const auto at=mark->pos;
        CHECK(at.y>0.);
        CHECK(at.y<.05);
        CHECK(mark->size==doctest::Approx(2.f*car.spec().wheelHalfWidth));
        const auto smoke=std::find_if(effects.all().begin(),effects.all().end(),[](auto p){return p.kind==Kind::TyreSmoke;});
        REQUIRE(smoke!=effects.all().end());
        CHECK(fx::volumeHeight(*smoke)>0.f);
        CHECK(smoke->pos.y>.2);
        // Locked rear wheels should leave a continuous ribbon at speed.
        for (const float side:{-1.f,1.f}) {
            const fx::Particle* previous=nullptr;
            int samples=0;
            for (const auto& p:effects.all()) if (p.kind==Kind::TyreSmoke && side*p.pos.x>0.) {
                if (previous) CHECK(glm::distance(p.pos,previous->pos)<.36);
                previous=&p;
                ++samples;
            }
            CHECK(samples>20);
        }
        effects.update({},{},3.f);
        REQUIRE(!effects.all().empty());
        CHECK(effects.all().front().pos==at);
        for (const auto& p:effects.all()) CHECK(p.kind==Kind::Skid);
        effects.update({},{},9.f);
        CHECK(effects.all().empty());
    }
    SUBCASE("loose surface") {
        for (int i=0;i<35;++i) step({.handbrake=true,.asphalt=false});
        CHECK(effects.all().empty());
    }
    SUBCASE("airborne") {
        car.teleport({10,50,5});
        world.bodies().SetLinearVelocity(car.id(),JPH::Vec3(10,0,20));
        for (int i=0;i<35;++i) step({.handbrake=true});
        CHECK(effects.all().empty());
    }
}

TEST_CASE("tyres: trails reserve particle room for an explosion") {
    fx::Particles effects;
    for (int i=0;i<3000;++i) {
        effects.skid({0,0,i},{0,0,i+1},{0,1,0},.2f,1.f);
        effects.tyreSmoke({0,0,i},{},1.f);
    }
    CHECK(effects.all().size()<=fx::Particles::kMax/2);
    effects.burst({},true);
    CHECK(std::any_of(effects.all().begin(),effects.all().end(),[](auto p){return p.kind==Kind::Blast;}));
}

TEST_CASE("tyres: smoke starts below half a metre and stays close to the road") {
    fx::Particles effects;
    effects.tyreSmoke({}, {},1.f);
    REQUIRE(effects.all().size()==1);
    CHECK(effects.all().front().size==doctest::Approx(.49f));
    for (int i=0;i<30;++i) effects.update({},{},phys::World::kStep);
    REQUIRE(effects.all().size()==1);
    const auto& p=effects.all().front();
    CHECK(p.size>.9f);
    CHECK(p.size<1.1f);
    CHECK(p.pos.y<.34);
    effects.update({},{},1.f);
    CHECK(effects.all().empty());
}

TEST_CASE("tyres: hot smoke builds with power and time, cools on release and tops out at seven metres") {
    const auto plume=[](gen::Model model) {
        phys::World world;
        vehicle_test::floor(world);
        phys::Vehicle car(world,gen::carSpec(model),{0,.3,0},0.f);
        vehicle_test::run(world,car,{},1.f);
        fx::Particles effects;
        double top=0.,early=0.;
        constexpr auto dt=phys::World::kStep;
        const auto step=[&](bool burn) {
            car.drive({.keys=true,.burnout=burn},dt);
            world.step();
            car.afterStep(&effects);
            effects.update({},{},dt);
        };
        for (int i=0;i<600;++i) {
            step(true);
            for (const auto& p:effects.all()) if (p.kind==Kind::TyreSmoke)
                top=std::max(top,p.pos.y+fx::volumeHeight(p));
            if (i==59) early=top;
        }
        CAPTURE(model); CAPTURE(early); CAPTURE(top);
        CHECK(early<1.4);
        CHECK(top>early+1.);
        CHECK(top<7.05);
        CHECK(effects.all().size()<fx::Particles::kMax/2);
        for (int i=0;i<300;++i) step(false);
        for (const auto& p:effects.all()) CHECK(p.kind!=Kind::TyreSmoke);
        for (int i=0;i<30;++i) step(true);
        REQUIRE(car.burningOut());
        for (const auto& p:effects.all()) if (p.kind==Kind::TyreSmoke) CHECK(p.life<1.55f);
        return top;
    };
    const auto small=plume(gen::Model::CruiserBike);
    const auto sport=plume(gen::Model::SuperBike);
    const auto car=plume(gen::Model::Saetta);
    CHECK(sport>small);
    CHECK(car>sport);
    CHECK(car>6.5);
}

TEST_CASE("tyres: standing burnouts keep spinning in first gear with steering and limited forward bite") {
    using M=gen::Model;
    constexpr auto dt=phys::World::kStep;
    for (auto type:{M::Sedan,M::Saetta,M::Hatchback,M::FormulaRed,M::SuperBike,M::CafeBike,M::CruiserBike}) {
        for (float turn:{0.f,1.f,-1.f}) {
            CAPTURE(int(type));
            CAPTURE(turn);
            phys::World world;
            vehicle_test::floor(world);
            phys::Vehicle car(world,gen::carSpec(type),{0,.3,0},0.f);
            vehicle_test::run(world,car,{},2.f);
            fx::Particles effects;
            const auto count=[&](Kind kind) {
                return std::count_if(effects.all().begin(),effects.all().end(),[&](const auto& p){return p.kind==kind;});
            };
            float peak=0.f, speed=0.f;
            bool cutting=false, restarted=false;
            for (int i=0;i<300;++i) {
                car.drive({.steer=turn,.keys=true,.burnout=true},dt);
                world.step();
                car.afterStep(&effects);
                effects.update({},{},dt);
                if (car.load()==0.f) cutting=true;
                else if (cutting) restarted=true;
                peak=std::max(peak,car.rpm()/car.spec().maxRpm);
                speed=std::max(speed,glm::length(car.velocity()));
                if (i==90 || i==180 || i==299) {
                    REQUIRE(car.burningOut());
                    CHECK(car.gear()==1);
                    CHECK(car.grip(2)<.1f);
                    CHECK(car.grip(0)>.9f);
                    CHECK(car.rearWheelspin()>6.f);
                    CHECK(count(Kind::TyreSmoke)>10);
                    CHECK(count(Kind::Skid)>0);
                }
            }
            CHECK(peak>.98f);
            CHECK(restarted);
            CHECK(speed<2.f);
            CHECK(car.position().z>.4f);
            const float yaw=world.bodies().GetAngularVelocity(car.id()).GetY();
            if (turn) CHECK(-turn*yaw>.15f);
            else {
                CHECK(std::abs(yaw)<.02f);
                CHECK(std::abs(car.position().x)<.05f);
                for (const auto& p:effects.all()) if (p.kind==Kind::Skid) {
                    CHECK(std::abs(p.vel.x)<.02f);
                    CHECK(std::abs(p.pos.x)==doctest::Approx(gen::isBike(type) ? 0.f : car.spec().track).epsilon(.05));
                }
            }
            vehicle_test::run(world,car,{},.7f);
            CHECK_FALSE(car.burningOut());
            CHECK(car.grip(2)>.8f);
            CHECK(car.rpm()<.35f*car.spec().maxRpm);
            CHECK(car.rearWheelspin()<1.f);
            CHECK(glm::length(car.velocity())<2.5f);
            vehicle_test::run(world,car,{1.f},4.f);
            CHECK(car.forwardSpeed()>7.f);
            for (int tick=0;tick<240 && car.gear()<2;++tick) vehicle_test::run(world,car,{1.f},dt);
            CHECK(car.gear()>1);
        }
    }
}

TEST_CASE("tyres: both pedals require a grounded slow start, releasing either gives normal control") {
    for (auto type:{gen::Model::Saetta,gen::Model::SuperBike}) {
        for (int action:{0,1,2}) {
            CAPTURE(int(type));
            CAPTURE(action);
            phys::World world;
            vehicle_test::floor(world);
            phys::Vehicle car(world,gen::carSpec(type),{0,.3,0},0.f);
            vehicle_test::run(world,car,{},1.f);
            const phys::DriveInput chord{.keys=true,.burnout=true};
            world.bodies().SetLinearVelocity(car.id(),JPH::Vec3(0,0,12));
            vehicle_test::run(world,car,chord,.2f);
            CHECK_FALSE(car.burningOut());
            REQUIRE(car.forwardSpeed()>6.f);
            car.teleport({4,40,4});
            vehicle_test::run(world,car,chord,.5f);
            CHECK_FALSE(car.burningOut());
            car.teleport({4,.3,4});
            vehicle_test::run(world,car,{},1.f);
            world.bodies().SetLinearVelocity(car.id(),JPH::Vec3(0,0,.8f));
            vehicle_test::run(world,car,chord,2.f);
            REQUIRE(car.burningOut());
            if (action==0) { // release brake
                vehicle_test::run(world,car,{.throttle=1.f,.keys=true},3.f);
                CHECK(car.forwardSpeed()>6.f);
            } else if (action==1) { // release gas
                vehicle_test::run(world,car,{.throttle=-1.f,.keys=true},1.f);
                CHECK(car.forwardSpeed()<.5f);
            } else { // reset
                car.teleport({20,.3,20});
                vehicle_test::run(world,car,{},.4f);
                CHECK(std::abs(car.forwardSpeed())<.2f);
            }
            CHECK_FALSE(car.burningOut());
            CHECK(car.grip(2)>.5f);
        }
    }
}
