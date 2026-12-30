#pragma once

#include "steering_scenarios.hpp"
#include "skid_keys.hpp"

TEST_CASE("skid keys require a forward run and a broadside slide before rolling backwards") {
    for (const float key:{-1.f,1.f}) {
        CAPTURE(key);
        phys::SkidKeys s;
        CHECK(s.update(key,-10.f,0.f,false)==key); // rolling backwards on a slope
        CHECK(s.update(key,16.f,0.f,false)==key);
        CHECK(s.update(key,-8.f,0.f,false)==key); // collision straight back
        s.update(0.f,-2.f,8.f,false);
        CHECK(s.update(key,-9.f,2.f,false)==key);
        s={};
        s.update(0.f,20.f,0.f,false);
        s.update(0.f,3.f,-16.f,false);
        CHECK(s.update(key,-12.f,1.f,false)==-key);
        CHECK(s.update(-key,-9.f,4.f,false)==key);
        CHECK(s.update(-key,-8.f,3.f,true)==-key); // explicit S
        CHECK(s.update(-key,-7.f,1.f,false)==-key);
        s.update(0.f,12.f,0.f,false);
        s.update(0.f,0.f,10.f,false);
        CHECK(s.update(key,-8.f,2.f,false)==-key);
        CHECK(s.update(key,-1.f,0.f,false)==key); // near stop ends the spin
        CHECK(s.update(key,-6.f,0.f,false)==key);
    }
}

TEST_CASE("skid keys keep continuous steering through the turn and restore it on forward motion") {
    for (const float key:{-1.f,1.f}) {
        phys::SkidKeys s;
        for (auto v:{glm::vec2{28.f,0.f},glm::vec2{3.f,17.f},glm::vec2{-11.f,6.f},glm::vec2{-9.f,0.f}})
            CHECK(s.update(key,v.x,v.y,false)==key);
        CHECK(s.update(0.f,-9.f,0.f,false)==0.f);
        CHECK(s.update(key,-9.f,0.f,false)==-key);
        CHECK(s.update(key,-2.f,-6.f,false)==-key);
        CHECK(s.update(key,.1f,-6.f,false)==key);
    }
}

TEST_CASE("skid keys turn the wheel on a real handbrake recovery in both directions") {
    for (float direction:{1.f,-1.f}) {
        CAPTURE(direction);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle car(world,gen::carSpec(gen::Model::Sedan),{0,.3,0},0.f);
        steering_test::accelerate(world,car,110.f/3.6f);
        for (int i=0;i<48;++i)
            steering_test::step(world,car,{.steer=direction,.handbrake=true,.keys=true});
        for (int i=0;i<142 && car.forwardSpeed()>-.9848f*glm::length(car.velocity());++i)
            steering_test::step(world,car,{.keys=true});
        REQUIRE(car.forwardSpeed()< -5.f);
        REQUIRE(car.gear()>=0);
        const auto heading=car.heading();
        const auto velocity=car.velocity();
        // drive() changes the wheel request, never position or velocity.
        car.drive({.steer=direction,.keys=true},phys::World::kStep);
        CHECK(glm::distance(velocity,car.velocity())==0.f);
        CHECK(car.steering()*direction<0.f);
        world.step();
        car.afterStep();
        for (int i=0;i<42;++i) steering_test::step(world,car,{.steer=direction,.keys=true});
        REQUIRE(car.forwardSpeed()< -2.f);
        const float turn=std::remainder(car.heading()-heading,6.28318530718f);
        CHECK(turn*direction>.3f);
    }
}

TEST_CASE("skid keys leave an ordinary reverse manoeuvre alone") {
    for (float direction:{1.f,-1.f}) {
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle car(world,gen::carSpec(gen::Model::Sedan),{0,.3,0},0.f);
        for (int i=0;i<60;++i) steering_test::step(world,car,{});
        for (int i=0;i<240 && car.forwardSpeed()>-6.f;++i)
            steering_test::step(world,car,{.throttle=-1.f,.keys=true});
        REQUIRE(car.forwardSpeed()< -4.f);
        REQUIRE(car.gear()<0);
        for (int i=0;i<12;++i)
            steering_test::step(world,car,{.throttle=-1.f,.steer=direction,.keys=true});
        CHECK(car.steering()*direction>.1f);
    }
}
