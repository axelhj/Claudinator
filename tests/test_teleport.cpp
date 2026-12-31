#include "play.hpp"
#include "gen/car.hpp"
#include "seat_frame.hpp"
#include "shared_plan.hpp"
#include "province_survey.hpp"
#include "air_travel.hpp"

#include <doctest.h>
#include <chrono>
#include <thread>

namespace {
bool settleAfterTravel(Play& play, Camera& camera) {
    for (int i = 0; i < 6000 && !play.settled(); ++i) {
        play.update({}, {}, 1.0f / 60.0f, camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return play.settled();
}
}

#include "recall_vehicle.hpp"

TEST_CASE("map teleport: distant arrival on foot and in a helicopter") {
    const auto& plan = plan42();
    REQUIRE(plan.station().has_value());
    Play play(plan, nullptr);
    Camera camera;
    play.spawn(plan.station()->pad(), 0.0f);
    REQUIRE(settleAfterTravel(play, camera));
    const auto target = plan.airfields().back().gate();
    SUBCASE("an occupied helicopter stays airborne") {
        REQUIRE(play.toggleCar());
        const auto* aircraft = play.plane();
        REQUIRE(aircraft != nullptr);
        play.teleport(target, camera);
        for (int i = 0; i < 6000 && !play.controllable(); ++i) {
            play.update({}, {}, 1.0f / 60.0f, camera);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        REQUIRE(play.plane() == aircraft);
        const auto p = aircraft->precisePosition();
        CHECK(glm::distance(glm::dvec2(p.x, p.z), target) < 1.0);
        CHECK(aircraft->altitude() > 35.0f);
        Play next(plan,nullptr);
        const glm::dvec3 shift(-town::kChartSpan,0.,0.);
        next.crossOcean(play,shift);
        REQUIRE(next.flying());
        CHECK(next.plane()->craft()==aircraft->craft());
        CHECK(glm::distance(next.travelPosition(),p+shift)<.001);
        CHECK(glm::distance(next.plane()->velocity(),aircraft->velocity())<.001);
        CHECK(next.controllable());
    }
    SUBCASE("on foot streams the gate before resuming") {
        play.teleport(target, camera);
        CHECK_FALSE(play.controllable());
        REQUIRE(settleAfterTravel(play, camera));
        const auto p = play.drawnFeet();
        CHECK(glm::distance(glm::dvec2(p.x, p.z), target) < 0.4);
        CHECK(std::abs(p.y - plan.airfields().back().height) < 0.3);
    }
    SUBCASE("an open sea click finds dry land") {
        const auto wet = plan.island().beachDir() * 4000.0;
        REQUIRE(plan.island().ground(wet) < 0);
        play.teleport(wet, camera);
        REQUIRE(settleAfterTravel(play, camera));
        CHECK(play.drawnFeet().y > 0);
    }
    CHECK(play.health() == 1.0f);
    CHECK(play.controllable());
}

TEST_CASE("map teleport: an open ocean window keeps its swimmer instead of jumping to chart zero") {
    const auto frame=town::province::window(town::planet(42)[0],{38,38});
    const town::Plan plan(frame);
    REQUIRE(town::travel::needsRemoteRespawn(plan));
    const auto target=town::province::centre(frame.province)+glm::dvec2(2145.25,-3203.75);
    REQUIRE(plan.island().ground(target)<-2.);
    Play play(plan,nullptr);
    Camera camera;
    play.teleport(target,camera);
    REQUIRE(settleAfterTravel(play,camera));
    REQUIRE(play.swimming());
    auto p=play.travelPosition();
    CHECK(glm::distance(target,glm::dvec2(p.x,p.z))<1.);
    play.hurtPlayer(1.f);
    for (int i=0;i<130;++i) play.update({},{},1.f/60.f,camera);
    CHECK(play.deathFade()==1.f);
    CHECK(play.health()==0.f);
    p=play.travelPosition();
    CHECK(glm::distance(target,glm::dvec2(p.x,p.z))<50.);
}

TEST_CASE("map teleport: a fighter leaves the apron at flying speed") {
    phys::World world;
    phys::Aircraft jet(world, gen::Craft::Fighter, plan42().island(), {0, 500, 0}, 0.47f);
    const glm::dvec3 target(480123.25, 3000, -180321.75);
    jet.teleport(target);
    CHECK(glm::distance(jet.precisePosition(0.0f), target) < 0.01);
    world.step();
    jet.afterStep();
    CHECK_FALSE(jet.crashed());
    CHECK(glm::length(jet.velocity()) > jet.spec().vTakeoff);
}

TEST_CASE("planetary ocean passage preserves motion and orientation in the next physics world") {
    phys::World from,to;
    terrain::Island land(42);
    land.setPlanet(); land.extendMainland();
    const double half=town::kChartSpan*.5;
    const glm::dvec3 at(half+.375,2500.,-12345.25),shift(-town::kChartSpan,0.,0.);
    phys::Aircraft jet(from,gen::Craft::Fighter,land,at,.7f);
    jet.teleport(at);
    jet.toggleGear();
    jet.fly({.throttle=.6f,.roll=.38f,.piloted=true},1.f/60.f);
    from.step(); jet.afterStep();
    phys::Aircraft other(to,jet.craft(),land,jet.precisePosition()+shift,0.f);
    other.resume(jet);
    CHECK(glm::distance(other.precisePosition(),jet.precisePosition()+shift)<.001);
    CHECK(glm::distance(other.forward(),jet.forward())<1.e-5f);
    CHECK(glm::distance(other.velocity(),jet.velocity())<.001f);
    CHECK(other.throttle()==jet.throttle());
    CHECK(other.gear()==jet.gear());
    phys::Boat motor(from,gen::BoatKind::Motor,{at.x,0.,at.z},.52f,{12,0,9});
    phys::Boat boat(to,motor.kind(),motor.precisePosition()+shift,0.f);
    boat.resume(motor);
    CHECK(glm::distance(boat.precisePosition(),motor.precisePosition()+shift)<.001);
    CHECK(glm::distance(boat.forward(),motor.forward())<1.e-5f);
    CHECK(glm::distance(boat.velocity(),motor.velocity())<.001f);
}

TEST_CASE("map teleport: a driver arrives in the same car facing the same way") {
    const auto& plan = plan42();
    Play play(plan, nullptr);
    Camera camera;
    float yaw = 0.0f;
    const auto start = Play::onSidewalk(plan, {0.0, 0.0}, yaw);
    play.spawn(start, yaw);
    REQUIRE(settleAfterTravel(play, camera));
    REQUIRE(play.toggleCar(85.0f));
    for (int i = 0; i < 900 && !play.driving(); ++i) play.update({}, {}, 1.0f / 60.0f, camera);
    REQUIRE(play.driving());
    const auto* car = play.car();
    const float heading = car->heading();
    const auto target = plan.airfields().back().gate();
    play.teleport(target, camera);
    for (int i = 0; i < 6000 && !play.controllable(); ++i) {
        play.update({}, {}, 1.0f / 60.0f, camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(play.controllable());
    REQUIRE(play.driving());
    REQUIRE(play.car() == car);
    const auto p = car->precisePosition();
    CHECK(glm::distance(glm::dvec2(p.x, p.z), target) < 0.4);
    CHECK(std::cos(car->heading() - heading) > 0.999f);
    CHECK(glm::length(car->velocity()) < 1.0f);

    Play next(plan,nullptr);
    const auto gate=plan.airfields().front().gate();
    const auto at=play.travelPosition();
    next.crossOcean(play,{gate.x-at.x,0.,gate.y-at.z});
    next.teleport(gate,camera);
    REQUIRE(settleAfterTravel(next,camera));
    REQUIRE(next.driving());
    REQUIRE(next.car()!=car);
    const auto arrived=next.travelPosition();
    CHECK(glm::distance(glm::dvec2(arrived.x,arrived.z),gate)<.5);
    CHECK(next.car()->spec().model==car->spec().model);
    CHECK(std::cos(next.car()->heading()-heading)>.999f);
    CHECK(next.carDamage(next.carId())==play.carDamage(play.carId()));
    CHECK(glm::length(next.car()->velocity())<1.f);
}

TEST_CASE("map teleport: a visible driver stays seated while driving away and after a handoff") {
    const auto frame=town::province::startingWindow(town::planet(42)[0]);
    const town::Plan plan(frame);
    REQUIRE(plan.airfields().size()>=2);
    People people(42);
    Play play(plan,&people);
    Camera camera;
    play.spawn(plan.airfields().front().gate(),0.f);
    REQUIRE(settleAfterTravel(play,camera));
    play.seatDriver(false);
    REQUIRE(play.driving());
    const auto checkPose=[&](Play& p) {
        REQUIRE(p.driving());
        CHECK_FALSE(p.boarding());
        const auto* car=p.car();
        const auto local=gen::carCabin(car->spec().model).seat;
        const auto expected=SeatFrame(*car,p.world().alpha()).at(local);
        glm::dvec3 feet;
        std::vector<glm::mat4> joints;
        REQUIRE(p.body(feet,joints));
        CHECK(glm::distance(feet,expected)<.001);
        CHECK(joints.size()==people.rig(0).joints.size()+1);
    };
    checkPose(play);
    const auto target=plan.airfields().back().gate();
    play.teleport(target,camera);
    REQUIRE(settleAfterTravel(play,camera));
    checkPose(play);
    play.setDrive({.throttle=1.f});
    for (int i=0;i<100;++i) play.update({},{},1.f/60.f,camera);
    checkPose(play);
    Play next(plan,&people);
    next.crossOcean(play,{});
    checkPose(next);
    next.teleport(plan.airfields().front().gate(),camera);
    REQUIRE(settleAfterTravel(next,camera));
    checkPose(next);
    next.cameraKey(CarCamera::View::FirstPerson);
    std::vector<glm::mat4> joints;
    glm::dvec3 feet;
    CHECK_FALSE(next.body(feet,joints));
    next.cameraKey(CarCamera::View::Behind);
    checkPose(next);
    REQUIRE(next.toggleCar());
    for (int i=0;i<300 && next.boarding();++i) next.update({},{},1.f/60.f,camera);
    CHECK(next.onFoot());
}

TEST_CASE("camera keys preserve independent walking and vehicle choices across boarding and travel") {
    using View = CarCamera::View;
    const auto& plan = plan42();
    Play play(plan, nullptr);
    Camera camera;
    float yaw = 0.f;
    const auto at = Play::onSidewalk(plan, {0., 0.}, yaw);
    play.spawn(at, yaw);
    REQUIRE(settleAfterTravel(play, camera));
    play.cameraKey(View::FirstPerson);
    REQUIRE(play.firstPerson());
    CHECK(play.vehicleView() == View::Behind);

    const auto changeSeat = [&](bool driving) {
        REQUIRE(play.toggleCar(85.f));
        for (int i = 0; i < 900 && (driving ? !play.driving() : !play.onFoot()); ++i)
            play.update({}, {}, 1.f/60.f, camera);
        REQUIRE(play.driving() == driving);
        REQUIRE(play.onFoot() != driving);
    };
    changeSeat(true);
    CHECK_FALSE(play.firstPerson());
    play.cameraKey(View::Behind);
    CHECK(play.vehicleView() == View::BehindFar);
    changeSeat(false);
    CHECK(play.firstPerson());
    play.cameraKey(View::Behind);
    CHECK_FALSE(play.firstPerson());
    changeSeat(true);
    CHECK(play.vehicleView() == View::BehindFar);
    play.cameraKey(View::FirstPerson);
    changeSeat(false);
    CHECK_FALSE(play.firstPerson());
    CHECK(play.vehicleView() == View::FirstPerson);
    play.cameraKey(View::FirstPerson);
    Play next(plan, nullptr);
    next.inheritCameraModes(play);
    next.spawn(at,yaw);
    REQUIRE(settleAfterTravel(next,camera));
    CHECK(next.firstPerson());
    CHECK(next.vehicleView() == View::FirstPerson);
}

TEST_CASE("map teleport: loading settles only the passenger while simulation clocks stand still") {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    Camera camera;
    REQUIRE(plan.station());
    play.spawn(plan.station()->pad(),0.f);
    REQUIRE(settleAfterTravel(play,camera));
    const auto destination=plan.airfields().back().gate();
    const auto start=play.time();
    const auto heat=play.policeRecord().history().clock;
    const auto fire=play.fires().seconds();
    SUBCASE("foot") { play.teleport(destination,camera); }
    SUBCASE("flight") {
        REQUIRE(play.toggleCar());
        REQUIRE(play.flying());
        play.teleport(destination,camera);
    }
    SUBCASE("ticket") {
        REQUIRE(play.spawnAtStation(0,true));
    }
    for (int i=0;i<6000 && !play.controllable();++i) {
        play.update({},{},0.f,camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(play.controllable());
    CHECK(play.time()==start);
    CHECK(play.fires().seconds()==fire);
    CHECK(play.policeRecord().history().clock==heat);
    if (play.flying()) CHECK(play.plane()->altitude()>35.f);
    play.update({},{},1.f/60.f,camera);
    CHECK(play.time()>start);
    CHECK(play.fires().seconds()>fire);
    CHECK(play.policeRecord().history().clock>heat);
}
