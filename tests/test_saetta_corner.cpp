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
