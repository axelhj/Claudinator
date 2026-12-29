#include "steering_scenarios.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>

namespace {
struct Crossing {
    float speed,steer,height,width,skew,phase;
    gen::Model model=gen::Model::SuperBike;
    bool ramp=false;
};

void crossSeam(const Crossing& c) {
    CAPTURE(c.model); CAPTURE(c.speed); CAPTURE(c.steer); CAPTURE(c.height);
    CAPTURE(c.width); CAPTURE(c.skew); CAPTURE(c.phase); CAPTURE(c.ramp);
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle bike(world,gen::carSpec(c.model),{0,.25,0},0.f);
    steering_test::accelerate(world,bike,c.speed);
    const auto start=bike.position();
    const float z=start.z+c.speed*(.37f+c.phase*phys::World::kStep);
    gen::CellColliders repair;
    repair.cell={};
    if (c.ramp) {
        // The clipped road mesh also produces short, slanted triangles at
        // changes of grade. Give the rider a continuous, raised patch.
        const auto band=[&](float a,float ah,float b,float bh) {
            const auto corner=[&](float x,float offset,float y) { return glm::vec3(x,y,z+offset+c.skew*x); };
            const auto p=corner(-12,a,ah),q=corner(-12,b,bh),r=corner(12,b,bh),s=corner(12,a,ah);
            repair.triangles.insert(repair.triangles.end(),{p,q,r,p,r,s});
        };
        band(0,0,1,c.height);
        band(1,c.height,c.width-1.f,c.height);
        band(c.width-1.f,c.height,c.width,0);
    } else {
        // The same square lip can meet the tyre at the leading corner
        // or directly under the axle depending on the fraction of a tick.
        repair.boxes.push_back({{0,c.height-.15f,z+c.width*.5f},{80,.15f,c.width*.5f},
                                glm::normalize(glm::vec2(-c.skew,1.f))});
    }
    world.addStatic(repair);
    int unloaded=0,air=0;
    float bounce=0,slide=0,peak=0,side=0,travel=0;
    for (int tick=0;tick<144;++tick) {
        steering_test::step(world,bike,{.throttle=1.f,.steer=c.steer,.keys=true});
        REQUIRE_FALSE(bike.bikeDown());
        air+=!bike.wheelsOnGround();
        const auto wheels=bike.wheels();
        for (int i:{0,2}) travel=std::max(travel,wheels[i][3].y-bike.spec().wheelR);
        unloaded+=bike.wheelsOnGround()!=4;
        bounce=std::max(bounce,std::abs(bike.velocity().y));
        peak=std::max(peak,bike.position().y-start.y);
        slide=std::max(slide,bike.bikeSlide());
        const auto right=glm::vec3(bike.body(1.f)[0]);
        side=std::max(side,std::abs(std::atan2(glm::dot(bike.velocity(),right),bike.forwardSpeed())));
    }
    if (c.width>2.f) CHECK(travel>.022f);
    CHECK(air<=(c.height>.1f ? 5 : 0));
    CHECK(unloaded<=12);
    CHECK(bounce<1.6f);
    CHECK(peak<.16f);
    CHECK(side<.069f);
    CHECK(slide==0.f);
    CHECK(bike.wheelsOnGround()==4);
    CHECK(bike.forwardSpeed()>.88f*c.speed);
    if (c.steer) CHECK(-c.steer*(bike.position().x-start.x)>12.f);
    else CHECK(std::abs(bike.position().x-start.x)<2.f);
}
}

TEST_CASE("motorcycle suspension takes a small pavement lip without the corner launching the frame") {
    for (float phase:{0.f,1.f/6.f,2.f/3.f}) {
        crossSeam({35.f,0.f,.06f,.65f,0.f,phase});
        crossSeam({55.f,0.f,.10f,.65f,.45f,phase});
        crossSeam({82.f,0.f,.10f,3.8f,.45f,phase});
        crossSeam({35.f,1.f,.15f,3.8f,.45f,phase});
    }
}

TEST_CASE("a banked motorcycle recovers from slanted and raised road seams on the intended course") {
    for (float phase:{0.f,.5f}) {
        crossSeam({35.f,1.f,.10f,3.8f,0.f,phase});
        crossSeam({70.f,1.f,.10f,.65f,.45f,phase});
        crossSeam({35.f,-1.f,.08f,2.4f,-.35f,phase,gen::Model::CruiserBike});
        crossSeam({48.f,1.f,.08f,2.4f,.35f,phase,gen::Model::CafeBike});
        crossSeam({55.f,1.f,.06f,4.f,.38f,phase,gen::Model::SuperBike,true});
    }
}

TEST_CASE("a real drop leaves motorcycle suspension fully extended until landing") {
    phys::World world;
    gen::CellColliders road;
    road.cell={};
    road.boxes={{{0,-.5f,-20},{20,.5f,20}},{{0,-2.5f,80},{20,.5f,80}}};
    world.addStatic(road);
    phys::Vehicle bike(world,gen::carSpec(gen::Model::SuperBike),{0,.25,-7},0.f);
    steering_test::accelerate(world,bike,0.f);
    world.bodies().SetLinearVelocity(bike.id(),JPH::Vec3(0,0,34.f));
    int airborne=0;
    float lowest=0.f;
    for (int tick=0;tick<96;++tick) {
        steering_test::step(world,bike,{.throttle=1.f,.keys=true});
        airborne+=bike.wheelsOnGround()==0;
        lowest=std::min(lowest,bike.position().y);
    }
    CHECK(airborne>=17);
    CHECK(lowest<-1.85f);
}

namespace {
struct Flight {
    float pitch;
    glm::vec2 shift;
    glm::vec3 velocity;
};

Flight crest(phys::BikePitch approach,phys::BikePitch air) {
    phys::World world;
    gen::CellColliders road;
    road.cell={};
    const auto section=[&](float a,float y,float b,float h) {
        const glm::vec3 p(-10,y,a),q(-10,h,b),r(10,h,b),s(10,y,a);
        road.triangles.insert(road.triangles.end(),{p,q,s,s,q,r});
    };
    section(-40,0,-12,0);
    section(-12,0,0,.6f);
    section(0,.6f,30,-12);
    world.addStatic(road);
    phys::Vehicle bike(world,gen::carSpec(gen::Model::SuperBike),{0,.25,-18},0.f);
    steering_test::accelerate(world,bike,0.f);
    world.bodies().SetLinearVelocity(bike.id(),JPH::Vec3(0,0,34.f));
    for (int i=0;i<60 && bike.wheelsOnGround();++i)
        steering_test::step(world,bike,{.keys=true,.pitch=approach});
    REQUIRE(bike.position().z>0.f);
    REQUIRE(bike.wheelsOnGround()==0);
    for (int i=0;i<18;++i) {
        steering_test::step(world,bike,{.keys=true,.pitch=air});
        REQUIRE(bike.wheelsOnGround()==0);
    }
    REQUIRE_FALSE(bike.bikeDown());
    return {std::asin(bike.body(1.f)[2].y),bike.riderShift(),bike.velocity()};
}
}

TEST_CASE("a crest carries the grounded rider's pitch into the jump without midair control") {
    using enum phys::BikePitch;
    const auto flat=crest(Neutral,Neutral);
    const auto forward=crest(Lower,Lower),back=crest(Lift,Lift);
    const auto reverse=crest(Lower,Lift),late=crest(Neutral,Lower);
    MESSAGE("pitch after 300 ms, forward/neutral/back: ",glm::degrees(forward.pitch)," / ",
            glm::degrees(flat.pitch)," / ",glm::degrees(back.pitch));
    CHECK(forward.pitch<flat.pitch-.08f);
    CHECK(back.pitch>flat.pitch+.08f);
    CHECK(reverse.shift.y<-.8f);
    CHECK(late.shift.y>.8f);
    CHECK(std::abs(reverse.pitch-forward.pitch)<.0001f);
    CHECK(std::abs(late.pitch-flat.pitch)<.0001f);
    CHECK(glm::distance(back.velocity,forward.velocity)<.001f);
}
