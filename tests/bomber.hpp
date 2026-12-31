#pragma once

#include "abandoned.hpp"
#include "gen/colliders.hpp"
#include "mesh_checks.hpp"
#include "people.hpp"
#include "play.hpp"
#include "shared_plan.hpp"

#include <chrono>
#include <thread>
#include <doctest.h>

TEST_CASE("bomber: a heavy twin prop with working gear and a clear flight deck") {
    const auto c=gen::Craft::Bomber;
    const auto s=gen::craftSpec(c),light=gen::craftSpec(gen::Craft::Cessna);
    CHECK(gen::propPlane(c));
    CHECK_FALSE(gen::jet(c));
    CHECK(gen::armed(c));
    CHECK(s.mass>5.f*light.mass);
    CHECK(s.rollRate<light.rollRate);
    CHECK(s.wingHalf.x>2.f*light.wingHalf.x);
    CHECK(s.wingHalf.x<town::abandoned::Field::halfWidth-1.);
    for (const auto& vertices:{gen::craftBody(c),gen::craftBody(c,true),gen::craftProp(c),gen::craftGear(c)}) {
        REQUIRE_FALSE(vertices.empty());
        mesh_checks::checkValid(vertices,.3f);
        for (const auto& v:vertices) {
            REQUIRE(std::abs(v.pos.x)<=12.01f);
            REQUIRE(v.pos.y>=0.f);
            REQUIRE(v.pos.y<5.25f);
            REQUIRE(std::abs(v.pos.z)<=8.01f);
        }
    }
}

namespace bomber_test {

inline void airstrip(phys::World& world,const town::Plan& plan,const town::abandoned::Field& field) {
    const auto a=field.at(-285.,0),b=field.at(255.,0);
    const auto lo=glm::min(a,b)-25.,hi=glm::max(a,b)+25.;
    const auto first=grid::cellAt(lo.x,lo.y),last=grid::cellAt(hi.x,hi.y);
    for (int x=first.x;x<=last.x;++x) for (int z=first.z;z<=last.z;++z)
        world.addStatic(gen::cellColliders(plan,{x,z}));
}

inline void roll(const town::Plan& plan,const town::abandoned::Field& field) {
    phys::World world;
    airstrip(world,plan,field);
    Planes planes(world,plan);
    const auto at=field.stand();
    std::vector<AircraftDraw> parked;
    planes.spectator(1.f,at,parked);
    REQUIRE(std::count_if(parked.begin(),parked.end(),[&](const auto& d) {
        return d.craft==gen::Craft::Bomber && glm::distance(d.origin,at)<.1;
    })==1);
    planes.update(at,[](auto){return true;});
    REQUIRE(planes.enter(at));
    const auto* a=planes.flown();
    REQUIRE(a->craft()==gen::Craft::Bomber);
    const auto step=[&](phys::FlightInput input) {
        planes.setInput(input);
        planes.fly(phys::World::kStep);
        world.step();
        planes.afterStep();
        REQUIRE_FALSE(a->crashed());
    };
    for (int i=0;i<120;++i) step({});
    REQUIRE(a->onGround());
    planes.toggleGear();
    step({});
    CHECK(a->gear()==1.f);
    CHECK(glm::length(a->velocity())<.2f);
    const auto door=planes.leave();
    REQUIRE(door);
    REQUIRE(planes.enter(*door));
    for (int i=0;i<1200 && a->onGround();++i)
        step({.throttle=1.f,.pitch=glm::length(a->velocity())>.9f*a->spec().vTakeoff ? 1.f : 0.f});
    REQUIRE_FALSE(a->onGround());
    const double roll=glm::distance(at,a->precisePosition());
    MESSAGE("Bomber lift-off after ",roll," m at ",glm::length(a->velocity())*3.6f," km/h");
    CHECK(roll<field.length-45.);
    const auto checkGear=[&](float scale) {
        CHECK(a->gear()==doctest::Approx(scale).epsilon(.001));
        std::vector<AircraftDraw> draws;
        planes.draws(1.f,draws);
        const auto it=std::find_if(draws.begin(),draws.end(),[](const auto& d){return d.craft==gen::Craft::Bomber;});
        REQUIRE(it!=draws.end());
        for (int i=2;i<3+gen::kCraftWheels;++i)
            CHECK(glm::length(glm::vec3(it->joints[i][0]))==doctest::Approx(scale).epsilon(.001));
    };
    for (int i=0;i<360;++i) {
        if (i==60 || i==210) planes.toggleGear();
        step({.throttle=1.f,.pitch=std::clamp(3.f*(.24f-a->forward().y),-1.f,1.f)});
        if (i==119 || i==269) checkGear(.5f);
        if (i==209) checkGear(0.f);
    }
    checkGear(1.f);
    CHECK(a->altitude()>12.f);
    CHECK(a->forward().y>0.f);
}

}

TEST_CASE("bomber: rolls clear of the timber hangar and climbs before the strip ends" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto fields=town::abandoned::sites(plan);
    REQUIRE_FALSE(fields.empty());
    bomber_test::roll(plan,fields.front());
}

TEST_CASE("bomber: touch down on a short strip and brake clear of the hangar" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto fields=town::abandoned::sites(plan);
    REQUIRE_FALSE(fields.empty());
    const auto& f=fields.front();
    phys::World world;
    bomber_test::airstrip(world,plan,f);
    const auto start=f.at(f.length*.5-5.,0.);
    const glm::dvec3 approach(start.x,f.height+1.6,start.y);
    phys::Aircraft a(world,gen::Craft::Bomber,plan.island(),approach,f.yaw()+3.14159265f);
    a.teleport(approach);
    int touchdown=-1;
    for (int i=0;i<1200;++i) {
        const auto speed=glm::length(a.velocity());
        if (touchdown>=0 && speed<.5f) break;
        a.fly({.throttle=-1.f,.pitch=touchdown<0 ? -.16f : 0.f,.brake=true,.piloted=true},phys::World::kStep);
        world.step();
        a.afterStep();
        if (a.onGround() && touchdown<0) touchdown=i;
        REQUIRE_FALSE(a.crashed());
    }
    const auto p=a.precisePosition();
    const auto local=f.local({p.x,p.z});
    MESSAGE("Bomber touchdown at tick ",touchdown,", stopped after ",glm::distance(approach,p)," m");
    CHECK(touchdown>0);
    CHECK(a.onGround());
    CHECK(local.x>-f.length*.5+9.);
    CHECK(std::abs(local.y)<3.);
    CHECK(glm::length(a.velocity())<.5f);
}

TEST_CASE("bomber: board the stored plane and hold release for three bombs a second" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto fields=town::abandoned::sites(plan);
    REQUIRE_FALSE(fields.empty());
    const auto& f=fields.front();
    People people(plan.seed());
    Play play(plan,&people);
    Camera camera;
    const auto door=gen::craftSpec(gen::Craft::Bomber).door;
    play.spawn(f.at(f.bay+f.halfDepth+4.,door.x),f.yaw());
    const auto settle=[&] {
        for (int i=0;i<6000 && !play.controllable();++i) {
            play.update({},{},1.f/60.f,camera);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        REQUIRE(play.controllable());
    };
    settle();
    for (int i=0;i<240 && !play.flying();++i) {
        play.update({.move=-glm::vec2(f.along)},{},1.f/60.f,camera);
        play.toggleCar();
    }
    REQUIRE(play.flying());
    REQUIRE(play.armedAircraft());
    REQUIRE(play.plane()->craft()==gen::Craft::Bomber);
    play.teleport(f.centre,camera);
    settle();
    REQUIRE(play.plane()->altitude()>30.f);
    for (int i=0;i<120;++i) {
        CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Missile));
        CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Incendiary));
        CHECK(play.firePayload()==(i%20==0));
        CHECK(play.bombReleased(play.shotsFired()));
        play.update({},{},1.f/60.f,camera);
    }
    CHECK(play.shotsFired()==6);
    CHECK(play.activeAirRounds()==6);
    // At 37 Hz a drop comes every 12 1/3 frames. Preserve the fraction
    // so the deadlines stay aligned throughout the raid.
    for (int i=0;i<111;++i) {
        const int expected=7+(3*i)/37;
        play.firePayload();
        CHECK(play.shotsFired()==expected);
        play.update({},{},1.f/37.f,camera);
    }
    CHECK(play.shotsFired()==15);
    REQUIRE(play.plane());
    CHECK_FALSE(play.plane()->crashed());

    // At 10 Hz the aircraft can only take four physics ticks per frame.
    // Every new bomb must follow its own free fall for that same interval.
    std::vector<weapons::AirRound> falling;
    for (int frame=0;frame<40;++frame) {
        REQUIRE(play.plane());
        if (play.firePayload()) {
            const auto* a=play.plane();
            falling.push_back(weapons::AirRound::launch(a->worldPoint({0,.35f,0}),
                a->forward(),a->velocity(),weapons::AirWeapon::Bomb));
        }
        play.update({},{},.1f,camera);
        std::vector<weapons::Draw> draws;
        play.weaponDraws(camera,draws,true);
        CAPTURE(frame);
        for (auto& bomb:falling) {
            for (int i=0;i<6;++i) bomb.advance(1./90.);
            REQUIRE(std::any_of(draws.begin(),draws.end(),[&](const auto& d) {
                return d.visual==weapons::Visual::Bomb && glm::distance(d.at,bomb.position)<.001;
            }));
        }
    }
    CHECK(falling.size()==12);
    REQUIRE(play.plane());
    CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Missile));
    REQUIRE(play.fireAircraft(weapons::AirWeapon::Cannon));
    const auto gun=play.shotsFired();
    CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Cannon));
    REQUIRE(play.firePayload());
    CHECK_FALSE(play.bombReleased(gun));
    CHECK(play.bombReleased(gun+1));
    std::vector<weapons::Draw> draws;
    play.weaponDraws(camera,draws,true);
    const auto muzzle=play.plane()->worldPoint({0,2.25f,8.04f});
    CHECK(std::any_of(draws.begin(),draws.end(),[&](const auto& d) {
        return d.visual==weapons::Visual::Tracer && glm::distance(d.at,muzzle)<.001;
    }));
}
