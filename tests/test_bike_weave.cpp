#include "steering_scenarios.hpp"

#include <algorithm>
#include <cmath>

namespace {
struct Sweep {
    float speed, grade, period;
    int reverseTicks;
    float crossSlope=0.f;
};

// Give each bike enough level road to run through the gears before
// the first crest. Use the actual run-up so it follows engine changes.
float approach(const gen::CarSpec& spec,float speed) {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle bike(world,spec,{0,.25,0},0.f);
    steering_test::accelerate(world,bike,speed);
    return bike.position().z+speed*.47f;
}

void rollingPavement(phys::World& world,const Sweep& s,float start) {
    gen::CellColliders floor;
    floor.cell={};
    const auto at=[&](float x,float z) {
        const float k=glm::two_pi<float>()/s.period;
        const float rise=s.grade/k*(1.f-std::cos(k*std::max(0.f,z-start)));
        return glm::vec3(x,rise+s.crossSlope*x,z);
    };
    float prev=-32.f;
    for (float z=start;z<start+800.f;z+=6.f) {
        for (int x=-384;x<384;x+=32) {
            const auto a=at(x,prev),b=at(x,z),c=at(x+32,z),d=at(x+32,prev);
            floor.triangles.insert(floor.triangles.end(),{a,b,d,d,b,c});
        }
        prev=z;
    }
    world.addStatic(floor);
}

void corner(const gen::CarSpec& spec,const Sweep& s) {
    CAPTURE(spec.model); CAPTURE(s.speed); CAPTURE(s.grade);
    CAPTURE(s.period); CAPTURE(s.reverseTicks); CAPTURE(s.crossSlope);
    phys::World world;
    rollingPavement(world,s,approach(spec,s.speed));
    phys::Vehicle bike(world,spec,{0,.25,0},0.f);
    steering_test::accelerate(world,bike,s.speed);
    const auto start=bike.position();
    float roll=0.f,slip=0.f,slide=0.f,bank=0.f;
    for (int tick=0;tick<480 && !bike.bikeDown();++tick) {
        const float steer=s.reverseTicks && (tick/s.reverseTicks)%2 ? -1.f : 1.f;
        steering_test::step(world,bike,{.throttle=1.f,.steer=steer,.keys=true});
        const auto right=glm::vec3(bike.body(1.f)[0]);
        const float angle=std::atan2(glm::dot(bike.velocity(),right),bike.forwardSpeed());
        roll=std::max(roll,std::abs(right.y));
        slip=std::max(slip,std::abs(angle));
        slide=std::max(slide,bike.bikeSlide());
        bank=std::max(bank,std::abs(bike.renderSway().y));
    }
    CHECK_FALSE(bike.bikeDown());
    CHECK(roll<.12f);
    CHECK(slip<.065f);
    CHECK(slide==0.f);
    CHECK(bank>.65f);
    CHECK(bike.forwardSpeed()>.75f*s.speed);
    if (!s.reverseTicks) CHECK(bike.position().x-start.x < -150.f);
}
}

TEST_CASE("a sustained highway turn follows a changing grade without tipping the motorcycle") {
    const auto sport=gen::carSpec(gen::Model::SuperBike);
    corner(sport,{42.f,.05f,180.f,0});
    corner(sport,{82.f,.03f,300.f,0});
    corner(gen::carSpec(gen::Model::CruiserBike),{42.f,.03f,300.f,0,.035f});
}

TEST_CASE("repeated committed steering reversals on rolling pavement do not build chassis roll") {
    const auto sport=gen::carSpec(gen::Model::SuperBike);
    corner(sport,{42.f,.05f,300.f,24});
    corner(sport,{55.f,.05f,300.f,24});
    corner(sport,{70.f,.03f,300.f,24});
    corner(sport,{82.f,.015f,300.f,24});
    corner(gen::carSpec(gen::Model::CafeBike),{42.f,.03f,300.f,55,-.035f});
    corner(gen::carSpec(gen::Model::CafeBike,gen::kCrimson),{55.f,.03f,300.f,32,.035f});
}
