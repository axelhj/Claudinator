#include "steering_scenarios.hpp"

namespace {
struct Bend {
    float radius{}, g{}, drift{}, speed{}, steer{};
};

Bend corner(gen::Model model,float kph,float throttle,bool handbrake=false,bool keys=true) {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle car(world,gen::carSpec(model),{0,.3f,0},0);
    steering_test::accelerate(world,car,kph/3.6f);
    glm::vec2 last(0);
    float arc=0.f,angle=0.f,slip=0.f;
    float start=0.f;
    for (int i=0;i<90;++i) {
        steering_test::step(world,car,{.throttle=throttle,.steer=1.f,.handbrake=handbrake,.keys=keys});
        const auto v=car.velocity();
        const glm::vec2 velocity(v.x,v.z);
        const auto speed=glm::length(velocity);
        const auto dir=velocity/std::max(.01f,speed);
        if (i==14) start=speed;
        if (i>=15) {
            arc+=speed*phys::World::kStep;
            angle+=std::atan2(dir.x*last.y-dir.y*last.x,glm::dot(dir,last));
            slip=std::max(slip,std::abs(std::remainder(std::atan2(dir.x,-dir.y)-car.heading(),6.2831853f)));
        }
        last=dir;
    }
    const float radius=arc/std::max(.001f,std::abs(angle));
    const float mean=.5f*(glm::length(car.velocity())+start);
    return {radius,mean*mean/(9.81f*radius),glm::degrees(slip),3.6f*glm::length(car.velocity()),car.steering()};
}
}

TEST_CASE("Saetta cornering follows the travel direction under power and leaves the handbrake effective") {
    for (auto model:{gen::Model::Saetta,gen::Model::SaettaSport}) {
        for (auto kph:{90.f,140.f}) {
            for (float gas:{.3f,1.f}) for (bool keys:{true,false}) {
                const auto t=corner(model,kph,gas,false,keys);
                MESSAGE(int(model)," ",kph," km/h keys=",keys," gas ",gas," R ",t.radius," g ",t.g,
                        " slip ",t.drift," exit ",t.speed," lock ",t.steer);
                CAPTURE(t.radius); CAPTURE(t.drift); CAPTURE(t.g);
                const bool low=kph<100.f;
                const auto maxRadius=keys ? (low?56.f:118.f) : (low?72.f:180.f);
                CHECK(t.radius<maxRadius*(gas>.5f ? 1.45f : 1.f));
                CHECK(t.drift<12.f);
                CHECK(t.speed>kph*.91f);
                CHECK(t.g<1.65f);
                if (keys && !low) CHECK(t.drift>1.f);
            }
            const auto brake=corner(model,kph,.0f,true);
            CHECK(brake.drift>40.f);
        }
    }
}

namespace {
struct Sweep {
    float peak=0.f, last=0.f, yaw=0.f, speed=0.f, upright=1.f, recovery=0.f, excursion=0.f, circle=0.f;
};

Sweep sweep(gen::Model model,float kph,float throttle,int brakeTicks,bool slalom=false) {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle car(world,gen::carSpec(model),{0,.3f,0},0);
    steering_test::accelerate(world,car,kph/3.6f);
    Sweep s;
    const auto start=car.position();
    auto centre=start;
    auto h=car.heading();
    for (int tick=0;tick<(kph<40.f?660:240); ++tick) {
        const bool locking=brakeTicks>0 && tick>=36 && tick<36+brakeTicks;
        const float side=brakeTicks>0 && tick>=36+brakeTicks ? 0.f : slalom && tick%84>=42 ? -1.f : 1.f;
        steering_test::step(world,car,{.throttle=throttle,.steer=side,.handbrake=locking,.keys=true});
        const auto v=car.velocity();
        s.speed=glm::length(glm::vec2(v.x,v.z))*3.6f;
        const auto angle=car.heading();
        s.excursion=std::max(s.excursion,glm::length(car.position()-start));
        if(tick==480) centre=car.position();
        if(tick>=480) s.circle=std::max(s.circle,glm::length(car.position()-centre));
        s.yaw+=std::remainder(angle-h,6.2831853f);
        h=angle;
        s.last=std::abs(glm::degrees(std::remainder(std::atan2(v.x,-v.z)-angle,6.2831853f)));
        s.peak=std::max(s.peak,s.last);
        s.upright=std::min(s.upright,car.body(1)[1].y);
        if(tick==36+brakeTicks+60) s.recovery=s.last;
    }
    return s;
}
}
TEST_CASE("Saetta stability catches a high-speed slide without disabling donuts or the handbrake") {
    for (auto model:{gen::Model::Saetta,gen::Model::SaettaSport}) {
        CAPTURE(model);
        const auto mild=sweep(model,20.f,.3f,0);
        CHECK(mild.peak<20.f);
        for(float start:{0.f,20.f}) {
            const auto donut=sweep(model,start,1.f,0);
            CAPTURE(start); CAPTURE(donut.excursion); CAPTURE(donut.circle);
            CHECK(donut.peak>45.f);
            CHECK(donut.yaw>glm::radians(850.f));
            CHECK(donut.excursion<20.f);
            CHECK(donut.circle<6.f);
            CHECK(donut.speed>8.f);
            CHECK(donut.upright>.9f);
        }
        for (auto speed:{60.f,90.f,140.f,210.f,265.f}) {
            CAPTURE(speed);
            const auto weave=sweep(model,speed,1.f,0,true);
            CHECK(weave.peak<15.f);
            CHECK(weave.speed>.85f*speed);
            CHECK(weave.upright>.90f);
            const auto pull=sweep(model,speed,1.f,20);
            CHECK(pull.peak>10.f);
            CHECK(pull.recovery<4.f);
            CHECK(pull.last<1.f);
            CHECK(pull.speed>.85f*speed);
        }
    }
}

TEST_CASE("braking immediately after a paved acceleration stops the car without driving through the brakes") {
    using M=gen::Model;
    for (auto model:{M::Saetta,M::SaettaSport,M::Sedan,M::Coupe,M::Roadster}) {
        for (float kmh:{60.f,100.f}) {
            CAPTURE(model); CAPTURE(kmh);
            phys::World world;
            steering_test::runway(world);
            phys::Vehicle car(world,gen::carSpec(model),{0,.25,0},0.f);
            steering_test::accelerate(world,car,kmh/3.6f);
            const auto start=car.position();
            for (int tick=0;tick<200 && car.forwardSpeed()>.1f;++tick) {
                steering_test::step(world,car,{.throttle=-1.f,.keys=true});
                if (tick==9) CHECK(car.forwardSpeed()*3.6f<kmh-4.f);
            }
            const float distance=car.position().z-start.z;
            const bool sport=gen::isSaetta(model);
            CHECK(std::abs(car.forwardSpeed())<.2f);
            CHECK(distance<(kmh==60.f ? (sport ? 11.f : 13.f) : (sport ? 29.f : 33.f)));
            CHECK(distance>(kmh==60.f ? 8.f : 23.f));
            MESSAGE("model ",int(model)," from ",kmh," km/h stopped in ",distance," m");
            CHECK(car.gear()>=0);
            CHECK(car.gear()<=1);
            for (int i=0;i<60;++i) steering_test::step(world,car,{.throttle=1.f,.keys=true});
            CHECK(car.forwardSpeed()>2.f);
        }
    }
}

TEST_CASE("road cars tighten their low-speed turning radius with sustained steering") {
    for (auto model:{gen::Model::Sedan,gen::Model::Suv,gen::Model::Coupe}) {
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle car(world,gen::carSpec(model),{0,.3,0},0.f);
        steering_test::accelerate(world,car,4.f);
        for (float input:{.66f,.82f,1.f,-1.f}) {
            for (int i=0;i<90;++i) {
                const auto gas=std::clamp(.17f+(4.f-car.forwardSpeed())*.7f,0.f,.45f);
                steering_test::step(world,car,{.throttle=gas,.steer=input,.keys=true});
            }
            const auto wheel=car.wheels()[0];
            const float tangent=std::abs(wheel[0].z/wheel[0].x);
            REQUIRE(tangent>.05f);
            const float before=std::tan(std::abs(car.steering())*phys::Vehicle::kMaxSteer);
            CHECK(before/tangent==doctest::Approx(.85f).epsilon(.02f));
        }
    }
}
