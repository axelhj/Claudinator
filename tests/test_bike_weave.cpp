#include "steering_scenarios.hpp"
#include "bike_corner.hpp"

#include <algorithm>
#include <cmath>

namespace {
struct Sweep {
    float speed, grade, period;
    int reverseTicks;
    float crossSlope=0.f;
};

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

namespace {
float mountainStop(gen::Model model,float grade,float side,bool brakeFirst) {
    CAPTURE(model); CAPTURE(grade); CAPTURE(side); CAPTURE(brakeFirst);
    phys::World world;
    gen::CellColliders floor;
    floor.cell={};
    const auto at=[&](float x,float z) { return glm::vec3(x,z*grade,z); };
    const auto a=at(-100,-50),b=at(-100,600),c=at(100,600),d=at(100,-50);
    floor.triangles={a,b,d,d,b,c};
    world.addStatic(floor);
    const auto slope=JPH::Quat::sRotation(JPH::Vec3::sAxisX(),-std::atan(grade));
    phys::Vehicle bike(world,gen::carSpec(model,gen::kScarlet),{0,.25,0},slope);
    const auto step=[&](float gas,float steer) {
        steering_test::step(world,bike,{.throttle=gas,.steer=steer,.keys=true});
    };
    for (int i=0;i<60;++i) step(0,0);
    constexpr float speed=100.f/3.6f;
    for (int i=0;i<900 && bike.forwardSpeed()<speed;++i) step(1,0);
    REQUIRE(bike.forwardSpeed()>=speed);
    if (!brakeFirst) for (int i=0;i<36;++i) step(0,side);
    const auto start=bike.position();
    float slide=0,slip=0,turn=0;
    for (int i=0;i<240 && bike.forwardSpeed()>.1f && !bike.bikeDown();++i) {
        const auto v=bike.velocity();
        step(-1,brakeFirst && i<12 ? 0.f : side);
        // The lean should ease over several frames, then reach the
        // braking line within half a second on even the heavier bikes.
        if (side && !brakeFirst) {
            const float bank=side*std::tan(bike.renderSway().y);
            if (i==2) {
                CHECK(bank>.8f);
                CHECK(bank<1.23f);
            }
            if (i==29) CHECK(std::abs(bank-.4f*phys::kBikeAsphalt)<.05f);
        }
        const auto across=glm::vec3(bike.body(1.f)[0]);
        if (i>=42 && i<54) turn-=side*glm::dot(bike.velocity()-v,across)/(12*9.81f*phys::World::kStep);
        if (bike.forwardSpeed()>8.f)
            slip=std::max(slip,std::abs(std::atan2(glm::dot(bike.velocity(),across),bike.forwardSpeed())));
        slide=std::max(slide,bike.bikeSlide());
    }
    const float distance=glm::distance(bike.position(),start);
    MESSAGE("grade ",grade," side ",side," brake first ",brakeFirst," distance ",distance," slide ",slide," slip ",slip," turn ",turn);
    CHECK_FALSE(bike.bikeDown());
    CHECK(slide==0.f);
    CHECK(slip<.08f);
    CHECK(std::abs(bike.forwardSpeed())<.2f);
    if (side) {
        CHECK(turn>.40f);
        CHECK(turn<.65f);
        CHECK(distance<55.f);
    }
    return distance;
}
}

TEST_CASE("mountain braking keeps both tyres tracking in either order of braking and steering") {
    for (auto model:{gen::Model::SuperBike,gen::Model::CafeBike,gen::Model::CruiserBike}) {
        const float flat=mountainStop(model,0,0,true);
        CHECK(mountainStop(model,.10f,0,true)<flat-.5f);
        CHECK(mountainStop(model,-.10f,0,true)>flat+.5f);
        for (float side:{-1.f,1.f}) for (bool brakeFirst:{false,true})
            mountainStop(model,-.10f,side,brakeFirst);
    }
}

TEST_CASE("a red cafe sport crosses a flat triangle seam under alternating power, braking and steering") {
    phys::World world;
    gen::CellColliders floor;
    floor.cell={0,0};
    floor.triangles={{-2500,0,-2000},{-2500,0,3000},{2500,0,-2000},
                     {2500,0,-2000},{-2500,0,3000},{2500,0,3000}};
    world.addStatic(floor);
    phys::Vehicle bike(world,gen::carSpec(gen::Model::CafeBike,gen::kCrimson),{0,.25,0},0.f);
    for (int i=0;i<60;++i) steering_test::step(world,bike,{});
    for (int i=0;i<1200 && bike.forwardSpeed()<50.f;++i)
        steering_test::step(world,bike,{.throttle=1.f,.keys=true});
    REQUIRE(bike.forwardSpeed()>=50.f);
    CHECK(bike.position().z<490.f);
    for (int i=0;i<540;++i) {
        const float bar=(i/12)%2?-1.f:1.f;
        steering_test::step(world,bike,{.throttle=i%12<4?-1.f:1.f,.steer=i%12<10?bar:0.f,.keys=true});
        REQUIRE_FALSE(bike.bikeDown());
        REQUIRE(std::abs(bike.velocity().y)<.4f);
        REQUIRE(bike.bikeSlide()==0.f);
    }
    CHECK(bike.position().z>510.f);
}

namespace {
float carStop(gen::Model model,float grade,float side) {
    phys::World world;
    gen::CellColliders floor;
    floor.cell={};
    const auto at=[&](float x,float z) { return glm::vec3(x,z*grade,z); };
    const auto a=at(-400,-100),b=at(-400,2000),c=at(400,2000),d=at(400,-100);
    floor.triangles={a,b,d,d,b,c};
    world.addStatic(floor);
    const auto slope=JPH::Quat::sRotation(JPH::Vec3::sAxisX(),-std::atan(grade));
    phys::Vehicle car(world,gen::carSpec(model),{0,.25,0},slope);
    steering_test::accelerate(world,car,100.f/3.6f);
    const auto start=car.position();
    float drift=0.f;
    for (int i=0;i<400 && car.forwardSpeed()>.2f;++i) {
        steering_test::step(world,car,{.throttle=-1.f,.steer=side,.keys=true});
        const auto across=glm::vec3(car.body(1.f)[0]);
        if (car.forwardSpeed()>8.f)
            drift=std::max(drift,std::abs(std::atan2(glm::dot(car.velocity(),across),car.forwardSpeed())));
    }
    const auto distance=glm::distance(car.position(),start);
    CAPTURE(model); CAPTURE(grade); CAPTURE(side); CAPTURE(distance);
    CHECK(std::abs(car.forwardSpeed())<.3f);
    CHECK(car.body(1.f)[1].y>.85f);
    CHECK(drift<.15f);
    if (side) CHECK(-side*(car.position().x-start.x)>1.f);
    return distance;
}
}
TEST_CASE("road cars brake and turn in both directions on slopes") {
    for (auto model:{gen::Model::Sedan,gen::Model::Taxi}) {
        const auto level=carStop(model,0,0);
        CHECK(carStop(model,.1f,0)<level-.5f);
        CHECK(carStop(model,-.1f,0)>level+.5f);
        const auto steep=carStop(model,-.12f,0);
        CAPTURE(level); CAPTURE(steep);
        CHECK(steep>=level*1.08f);
        CHECK(steep<=level*1.12f);
        for (auto grade:{-.1f,0.f,.1f}) for (auto side:{-1.f,1.f}) carStop(model,grade,side);
    }
}
