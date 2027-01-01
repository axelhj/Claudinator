#include "vehicle_test.hpp"
#include "traffic_loop.hpp"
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

TEST_CASE("tyres: hot smoke moves behind the wheel, cool smoke barely drifts") {
    fx::Particles effects;
    effects.tyreSmoke({},{0,0,45},1.f,0.f);
    effects.tyreSmoke({},{},1.f,1.f,{1,0,0});
    effects.tyreSmoke({},{},1.f,1.f,{-1,0,0});
    for (int i=0;i<60;++i) effects.update({},{0,8},phys::World::kStep);
    REQUIRE(effects.all().size()==3);
    const auto& p=effects.all();
    CHECK(p[0].tyreHeat()==0.f);
    CHECK(glm::length(glm::dvec2(p[0].pos.x,p[0].pos.z))<.32);
    REQUIRE(p[1].tyreHeat()==1.f);
    CHECK((p[1].lift>=.735f && p[1].lift<=.981f));
    CHECK((p[1].pos.y>.81 && p[1].pos.y<1.20));
    CHECK((p[1].pos.x<-.23 && p[2].pos.x>.23));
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

TEST_CASE("tyres: hot Formula burnouts triple the plume, loose earth throws only soil") {
    for (bool paved:{true,false}) {
        phys::World world;
        vehicle_test::floor(world);
        phys::Vehicle car(world,gen::carSpec(gen::Model::FormulaRed),{0,.3,0},0.f);
        vehicle_test::run(world,car,{},1.f);
        fx::Particles effects;
        int early=0,hot=0;
        for (int i=0;i<420;++i) {
            car.drive({.keys=true,.asphalt=paved,.burnout=true,.bareGround=!paved},phys::World::kStep);
            world.step();
            car.afterStep(&effects);
            for (const auto& p:effects.all()) {
                if (!paved) REQUIRE(p.kind==Kind::Dust);
                if (p.kind==Kind::Skid) continue;
                if (paved) REQUIRE(p.kind==Kind::TyreSmoke);
                else CHECK(p.phase<0.f);
                early+=i<60;
                hot+=i>=360;
            }
            effects.clear();
        }
        REQUIRE(early>35);
        CHECK(hot==doctest::Approx(3*early).epsilon(.06));
    }
}

TEST_CASE("tyres: burnouts require a grounded slow start and launch until timeout or throttle lift") {
    using M=gen::Model;
    for (auto type:{M::Sedan,M::Saetta,M::FormulaRed,M::SuperBike,M::CafeBike}) {
        for (int action:{0,1,2,3}) {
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
            if (action==0 || action==3) { // Release brake while rolling backwards.
                world.bodies().SetLinearVelocity(car.id(),JPH::Vec3(.6f,0,-.8f));
                constexpr auto dt=phys::World::kStep;
                const phys::DriveInput gas{.throttle=.4f,.keys=true};
                for (int i=0;i<(action ? 30 : 180);++i) {
                    vehicle_test::run(world,car,gas,dt);
                    REQUIRE(car.load()==1.f);
                }
                CHECK(car.grip(2)>.5f);
                if (action) vehicle_test::run(world,car,{},dt);
                else CHECK(car.forwardSpeed()>6.f);
                vehicle_test::run(world,car,gas,dt);
                CHECK(car.load()<.6f);
                vehicle_test::run(world,car,{},.15f); // Let the last drive impulse leave the bike grip budget.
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

namespace {
struct BrakeRun {
    int frames=0, firstMark=-1, firstPuff=-1, marks=0, smoke=0;
    float lift=0.f;
};

BrakeRun hardStop(gen::Model model,float speed,float grade=0.f,int release=0) {
    phys::World world;
    gen::CellColliders floor;
    floor.cell={0,0};
    floor.triangles={{-250,grade*100,-100},{-250,-grade*3000,3000},{250,grade*100,-100},
                     {250,grade*100,-100},{-250,-grade*3000,3000},{250,-grade*3000,3000}};
    world.addStatic(floor);
    phys::Vehicle car(world,gen::carSpec(model),{0,.4,0},0.f);
    vehicle_test::run(world,car,{},1.f);
    constexpr float dt=phys::World::kStep;
    for (int i=0;i<3000 && car.forwardSpeed()<speed;++i) vehicle_test::run(world,car,{1.f},dt);
    REQUIRE(car.forwardSpeed()>=speed);
    if (release) {
        vehicle_test::run(world,car,{.brake=true},1.95f);
        vehicle_test::run(world,car,{},release*dt);
    }
    fx::Particles effects;
    BrakeRun stop;
    for (;stop.frames<500 && car.forwardSpeed()>1.f;++stop.frames) {
        car.drive({.throttle=-1.f,.keys=true},dt);
        world.step();
        const auto start=effects.all().size();
        car.afterStep(&effects);
        for (auto k=start;k<effects.all().size();++k) {
            const auto& p=effects.all()[k];
            if (p.kind==Kind::Skid && !stop.marks++) stop.firstMark=stop.frames;
            if (p.kind==Kind::TyreSmoke) {
                if (!stop.smoke++) stop.firstPuff=stop.frames;
                stop.lift=std::max(stop.lift,p.lift);
            }
        }
        effects.update({},{},dt);
    }
    REQUIRE(stop.frames<500);
    MESSAGE("model ",int(model)," speed ",speed," grade ",grade," release ",release," ticks ",stop.frames,
            " marks ",stop.marks," at ",stop.firstMark," smoke ",stop.smoke," at ",stop.firstPuff," lift ",stop.lift);
    return stop;
}
}

TEST_CASE("tyres: motorway stops lay rubber halfway and smoke near the end, heavier loads build more") {
    using M=gen::Model;
    const auto low=hardStop(M::Sedan,20.f);
    CHECK(low.smoke==0);
    CHECK(low.marks==0);
    const auto car=hardStop(M::Sedan,120.f/3.6f);
    CHECK(car.firstMark>.4f*car.frames);
    CHECK(car.firstMark<.62f*car.frames);
    CHECK(car.firstPuff>.7f*car.frames);
    CHECK(car.firstPuff<car.frames);
    CHECK(car.smoke>0);
    CHECK(car.smoke<40);
    const auto hill=hardStop(M::Sedan,120.f/3.6f,.14f);
    CHECK(hill.frames>car.frames);
    CHECK(hill.smoke>car.smoke);
    const auto truck=hardStop(M::Semi,32.f);
    CHECK(truck.smoke>hill.smoke);
    CHECK(truck.lift>hill.lift);
    const auto warm=hardStop(M::Sedan,42.f,0.f,12);
    CHECK(warm.firstPuff>=0);
    CHECK(warm.firstPuff<15);
    const auto cool=hardStop(M::Sedan,42.f,0.f,1200);
    CHECK(cool.smoke==0);
}

TEST_CASE("traffic: the service brake slows for a bend without tyre smoke or skidmarks") {
    traffic::Lanes graph;
    traffic::Lane lane;
    lane.speed=22.f;
    lane.pts={{0.,-210.},{0.,0.}};
    for (int angle=1;angle<=90;++angle) {
        const double a=glm::radians(double(angle));
        lane.pts.emplace_back(70.*(1.-std::cos(a)),70.*std::sin(a));
    }
    lane.pts.emplace_back(235.,70.);
    lane.at.push_back(0.);
    for (std::size_t k=1;k<lane.pts.size();++k)
        lane.at.push_back(lane.at.back()+glm::distance(lane.pts[k],lane.pts[k-1]));
    graph.lanes.push_back(lane);
    phys::World world;
    flatJunctions(world);
    phys::Vehicle car(world,gen::carSpec(gen::Model::Sedan),{0.,.1,-205.},0.f);
    traffic::Driver driver(graph,0,5.,car.spec().wheelbase,7);
    fx::Particles effects;
    constexpr auto dt=phys::World::kStep;
    int light=0;
    float approach=0.f,corner=0.f;
    for (int i=0;i<1800 && driver.along()<330.;++i) {
        auto input=driver.update(sense(car),dt);
        light+=input.brakePressure>0.f && input.brakePressure<.15f;
        car.drive(input,dt);
        world.step();
        car.afterStep(&effects);
        if (driver.along()<160.) approach=car.forwardSpeed();
        if (driver.along()<240.) corner=car.forwardSpeed();
        REQUIRE(effects.all().empty());
    }
    CHECK(approach>20.f);
    CHECK(corner<16.f);
    CHECK(light>5);
    CHECK(driver.along()>=330.);
}
