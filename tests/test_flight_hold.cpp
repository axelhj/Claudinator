#include "aircraft.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <cmath>

namespace {
constexpr gen::Craft fixed[]{gen::Craft::Cessna,gen::Craft::Ultralight,gen::Craft::Jet,
                             gen::Craft::Widebody,gen::Craft::Fighter};

bool fly(phys::World& world,phys::Aircraft& plane,float seconds,phys::FlightInput in={.piloted=true}) {
    for (int step=0;step<int(std::round(60.f*seconds));++step) {
        if (step%3==0) plane.fly(in,3*phys::World::kStep);
        world.step();
        plane.afterStep();
        if (plane.crashed()) return false;
    }
    return true;
}
float heading(const phys::Aircraft& plane) {
    const auto nose=plane.forward();
    return std::atan2(nose.x,nose.z);
}
}

TEST_CASE("autopilot: five fixed wings capture heading, altitude and speed after a bank near north") {
    const terrain::Island land(42);
    for (auto kind:fixed) for (float sign:{-1.f,1.f}) {
        CAPTURE(int(kind)); CAPTURE(sign);
        phys::World world;
        phys::Aircraft plane(world,kind,land,{0,2500,0},sign*3.13f);
        CHECK_FALSE(plane.toggleFlightHold());
        plane.teleport({4.e6,2500,-4.e6});
        if (gen::jet(kind)) plane.toggleGear();
        REQUIRE(plane.toggleFlightHold());
        REQUIRE(fly(world,plane,16.f));
        REQUIRE(plane.flightHold());
        const auto& spec=plane.spec();
        REQUIRE(fly(world,plane,.72f,{.pitch=sign*.11f/spec.pitchRate,.roll=sign*.44f/spec.rollRate,.piloted=true}));
        CHECK_FALSE(plane.flightHold());
        REQUIRE(std::abs(plane.body(1.f)[0].y)>.16f);
        const auto yaw=heading(plane);
        const auto height=plane.precisePosition().y;
        const auto speed=glm::length(plane.velocity());
        REQUIRE(plane.toggleFlightHold());
        REQUIRE(fly(world,plane,42.f));
        REQUIRE(plane.flightHold());
        const auto heightError=plane.precisePosition().y-height;
        const auto angle=std::remainder(heading(plane)-yaw,6.2831853f);
        const auto error=glm::length(plane.velocity())-speed;
        MESSAGE("Airframe " << int(kind) << ", height drift " << heightError << " m, heading " << angle
                << " rad, speed " << error << " m/s");
        CHECK(std::abs(angle)<.006f);
        CHECK(std::abs(plane.body(1.f)[0].y)<.008f);
        CHECK(std::abs(heightError)<1.5);
        CHECK(std::abs(error)<.7f);
        CHECK(std::abs(plane.velocity().y)<.15f);
        CHECK_FALSE(plane.toggleFlightHold());
        CHECK_FALSE(plane.flightHold());
    }
}

TEST_CASE("autopilot: manual inputs, leaving the plane, teleport and loss of power disengage") {
    const terrain::Island land(42);
    for (auto kind:fixed) {
        phys::World world;
        phys::Aircraft plane(world,kind,land,{0,3200,0},.6f);
        plane.teleport({0,3200,0});
        for (auto in:{phys::FlightInput{.roll=.1f,.piloted=true},phys::FlightInput{.pitch=.1f,.piloted=true},
                      phys::FlightInput{.rudder=-.1f,.piloted=true},phys::FlightInput{.throttle=.1f,.piloted=true},
                      phys::FlightInput{.brake=true,.piloted=true},phys::FlightInput{}}) {
            REQUIRE(plane.toggleFlightHold());
            plane.fly(in,phys::World::kStep);
            CHECK_FALSE(plane.flightHold());
        }
        REQUIRE(plane.toggleFlightHold());
        plane.teleport({0,3000,0});
        CHECK_FALSE(plane.flightHold());
        REQUIRE(plane.toggleFlightHold());
        plane.hit(phys::Aircraft::kBlastJ);
        CHECK_FALSE(plane.flightHold());
        CHECK_FALSE(plane.toggleFlightHold());
    }
}

TEST_CASE("autopilot: widebody retains its trim and target across a change of ocean chart") {
    const terrain::Island land(42);
    phys::World w;
    phys::Aircraft a(w,gen::Craft::Widebody,land,{0,3800,0},2.1f);
    a.teleport({2000,3800,0});
    a.toggleGear();
    REQUIRE(a.toggleFlightHold());
    REQUIRE(fly(w,a,12.f));
    const auto at=a.precisePosition();
    const float h=heading(a);
    phys::World other;
    phys::Aircraft b(other,gen::Craft::Widebody,land,{at.x-1.e6,at.y,at.z},0.f);
    b.resume(a);
    CHECK(b.flightHold());
    REQUIRE(fly(other,b,48.f));
    CHECK(b.flightHold());
    CHECK(std::abs(heading(b)-h)<.005f);
    CHECK(std::abs(b.precisePosition().y-3800.)<1.5);
    CHECK(std::abs(b.velocity().y)<.1f);
}

TEST_CASE("autopilot: high cruise trim survives a gust and configuration changes") {
    const terrain::Island land(42);
    for (auto kind:fixed) {
        CAPTURE(int(kind));
        phys::World w;
        phys::Aircraft a(w,kind,land,{0,5100,0},.2f);
        a.teleport({4.e6,5100,4.e6});
        if (gen::jet(kind)) a.toggleGear();
        const float cruise=a.spec().vMax*.85f;
        REQUIRE(a.toggleFlightHold());
        REQUIRE(fly(w,a,7.f));
        // Bring each model up to the test speed without a crash impulse
        // or a long chase up the drag curve. Re-engage once at cruise.
        for (int step=0;step<360 && std::abs(glm::length(a.velocity())-cruise)>1.f;++step) {
            const float speed=glm::length(a.velocity());
            const float target=speed+std::clamp(cruise-speed,-7.f,7.f);
            w.bodies().SetLinearVelocity(a.id(),phys::toJolt(glm::normalize(a.velocity())*target));
            REQUIRE(fly(w,a,phys::World::kStep));
        }
        REQUIRE(a.flightHold());
        CHECK_FALSE(a.toggleFlightHold());
        REQUIRE(a.toggleFlightHold());
        const auto v=glm::length(a.velocity());
        const auto y=a.precisePosition().y;
        const auto yaw=heading(a);
        REQUIRE(fly(w,a,8.f));
        const auto gust=glm::vec3(3.1f,-4.f,.7f);
        w.bodies().SetLinearVelocity(a.id(),phys::toJolt(a.velocity()+gust));
        if (gen::jet(kind)) a.toggleGear();
        REQUIRE(fly(w,a,42.f));
        CHECK(a.flightHold());
        const double drift=a.precisePosition().y-y;
        const float course=std::remainder(heading(a)-yaw,6.2831853f);
        MESSAGE("Cruise " << v << " m/s, altitude error " << drift << " m, course " << course << " rad");
        CHECK(std::abs(v-cruise)<2.);
        CHECK(std::abs(course)<.009f);
        CHECK(std::abs(drift)<1.5);
        CHECK(std::abs(a.velocity().y)<.12f);
        CHECK(std::abs(glm::length(a.velocity())-v)<1.f);
    }
}

TEST_CASE("fixed-wing departure: take off along the runway and hold after a climb") {
    const auto& plan=planOf(town::planet(42).front());
    const auto& strips=plan.airfields();
    const auto which=std::find_if(strips.begin(),strips.end(),[](const auto& a){return a.military;});
    REQUIRE(which!=strips.end());
    const auto& base=*which;
    phys::World w;
    const auto p=base.at(-base.length*.5+30.,0.);
    const float yaw=float(std::atan2(base.along.x,base.along.y));
    phys::Aircraft a(w,gen::Craft::Fighter,plan.island(),{p.x,base.height,p.y},yaw);
    REQUIRE(fly(w,a,1.5f));
    REQUIRE(a.onGround());
    for (int i=0;i<60*20 && a.altitude()<210.f;++i) {
        phys::FlightInput in{.throttle=1.f,.piloted=true};
        if (glm::length(a.velocity())>a.spec().vTakeoff*.9f)
            in.pitch=std::clamp(2.f*(.22f-a.forward().y),-.6f,.6f);
        in.roll=std::clamp(-2.f*a.body(1.f)[0].y,-1.f,1.f);
        a.fly(in,phys::World::kStep);
        w.step();
        a.afterStep();
        REQUIRE_FALSE(a.crashed());
    }
    REQUIRE(a.altitude()>200.f);
    a.toggleGear();
    const auto height=a.precisePosition().y;
    const float speed=glm::length(a.velocity());
    REQUIRE(a.toggleFlightHold());
    REQUIRE(fly(w,a,32.f));
    REQUIRE(a.flightHold());
    MESSAGE("Fighter from runway at " << speed*3.6f << " km/h, delta Y "
            << a.precisePosition().y-height << " m, final climb " << a.velocity().y << " m/s");
    CHECK(std::abs(a.precisePosition().y-height)<1.5);
    CHECK(std::abs(glm::length(a.velocity())-speed)<.8f);
    CHECK(std::abs(a.velocity().y)<.12f);
}
