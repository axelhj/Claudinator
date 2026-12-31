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
