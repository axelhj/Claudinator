#include "play.hpp"
#include "gen/airfield.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <chrono>
#include <thread>

TEST_CASE("news helicopter: an open lobby cannot intercept F on the helipad") {
    const auto& plan=plan42();
    REQUIRE(plan.station());
    const auto& site=*plan.station();
    const auto entrance=site.door();
    Camera camera;
    Play play(plan,nullptr);
    play.spawn({entrance.x,entrance.z},std::atan2(-site.front.x,site.front.y));
    for (int i=0;i<6000 && !play.settled();++i) {
        play.update({}, {}, 1.f/60.f, camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(6));
    }
    REQUIRE(play.settled());
    const auto walk=[&](glm::vec2 m,int frames) {
        for (int i=0;i<frames;++i) play.update({.move=m},{},1.f/60.f,camera);
    };
    const auto toPad=[&]() {
        auto q=play.drawnFeet();
        return site.pad()-glm::dvec2(q.x,q.z);
    };
    walk(-site.front,12);
    walk({},10);
    REQUIRE(play.interior());
    REQUIRE(play.interior()->facility==gen::Facility::Newsroom);
    REQUIRE_FALSE(play.toggleInterior());
    REQUIRE(play.toggleCar());
    walk({},45);
    REQUIRE(std::abs(play.drawnFeet().y-site.roof())<.08);
    CHECK_FALSE(play.insideBuilding());
    for (int i=0;i<190 && glm::length(toPad())>2.8;++i) walk(glm::normalize(toPad()),1);
    walk({},42);
    REQUIRE(glm::length(toPad())<3.);
    REQUIRE_FALSE(play.atLift());
    REQUIRE_FALSE(play.insideBuilding());
    REQUIRE_FALSE(play.toggleInterior());
    REQUIRE(play.toggleCar());
    REQUIRE(play.flying());
    CHECK(play.plane()->craft()==gen::Craft::Heli);
    walk({},12);
    CHECK_FALSE(play.interior());
    REQUIRE(play.toggleCar());
    walk({},30);
    REQUIRE_FALSE(play.toggleInterior());
    REQUIRE(play.toggleCar());
    CHECK(play.flying());
}

namespace aircraft_visits {
constexpr float tick=phys::World::kStep;
bool settle(Play& play, Camera& camera, bool flight=false) {
    for (int i=0;i<6000;++i) {
        play.update({}, {},tick,camera);
        if (flight ? play.controllable() : play.settled()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}

void revisit(const town::Plan& plan) {
    const auto airport=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](const auto& a) {
        return a.widebodyAirport();
    });
    REQUIRE(airport!=plan.airfields().end());
    const auto apron=airport->at(0.,airport->apronFrom()+65.);
    Play play(plan,nullptr);
    Camera camera;
    const auto fleet=[&] {
        std::vector<AircraftDraw> draws;
        play.planes(draws);
        std::erase_if(draws,[&](const auto& d) {
            return glm::distance(apron,glm::dvec2(d.origin.x,d.origin.z))>350.;
        });
        return draws;
    };
    const auto burnt=[](const auto& planes) {
        return std::count_if(planes.begin(),planes.end(),[](const auto& d){return d.burnt;});
    };
    play.spawn(apron,0);
    REQUIRE(settle(play,camera));
    const auto before=fleet();
    REQUIRE(before.size()>=7);
    REQUIRE(burnt(before)==0);
    // Stand at the far end of this runway. The apron has left the
    // physics window but the parked fleet is still in visual range.
    const auto runway=airport->at(1650.,0.);
    play.teleport(runway,camera);
    REQUIRE(settle(play,camera));
    CHECK(burnt(fleet())==0);
    camera.place({runway.x,airport->height+35.,runway.y});
    for (int i=0;i<210;++i) play.debugFlight(camera,tick);
    play.landFromDebugFlight(camera);
    REQUIRE(settle(play,camera));
    CHECK(burnt(fleet())==0);
    play.teleport(apron,camera);
    REQUIRE(settle(play,camera));
    const auto after=fleet();
    MESSAGE(burnt(after)<<" of "<<after.size()<<" aircraft burnt on return");
    CHECK(after.size()==before.size());
    CHECK(burnt(after)==0);
}

TEST_CASE("aircraft stands: debug flight does not drop a parked fleet outside the collider ring" *
          doctest::test_suite("full")) {
    revisit(plan42());
}

TEST_CASE("aircraft stands: sparse regional arrivals keep the whole apron at distant coordinates" *
          doctest::test_suite("full")) {
    using namespace town::province;
    // Replicate an airport ticket. Only detail the provinces that the
    // normal arrival would request around a distant widebody airport.
    const auto home=startingWindow(town::planet(42).front());
    std::vector<town::Airfield> fields;
    windowSurvey(terrainBase(home),home,fields);
    auto field=std::find_if(fields.begin(),fields.end(),[](const auto& a) {
        return a.widebodyAirport() && glm::length(a.centre)>1.e6;
    });
    REQUIRE(field!=fields.end());
    MESSAGE("Regional arrival at "<<field->centre.x<<", "<<field->centre.y);
    const auto frame=around(home,field->centre);
    REQUIRE(frame.neighbours!=15);
    revisit(town::Plan(frame));
}

TEST_CASE("aircraft stands: a parked rooftop helicopter survives unloading its supporting roof") {
    const auto& plan=plan42();
    REQUIRE(plan.station());
    const auto pad=plan.station()->pad();
    const auto y=float(plan.station()->roof());
    const glm::dvec3 at(pad.x,y,pad.y);
    phys::World world;
    Planes planes(world,plan);
    gen::CellColliders floor;
    floor.cell=grid::cellAt(pad.x,pad.y);
    const auto p=glm::vec2(pad-grid::cellOrigin(floor.cell));
    const glm::vec3 a(p.x-12,y,p.y-12), b(p.x-12,y,p.y+12), c(p.x+12,y,p.y-12), d(p.x+12,y,p.y+12);
    floor.triangles={a,b,c,c,b,d};
    auto surface=world.addStatic(floor);
    const auto loaded=[&](glm::dvec2 q){return glm::distance(q,pad)<80.;};
    const auto advance=[&] {
        for (int i=0;i<210;++i) {
            planes.fly(tick);
            world.step();
            planes.afterStep();
        }
    };
    planes.update(at,loaded);
    REQUIRE(planes.count()==1);
    advance();
    REQUIRE_FALSE(planes.takeParkedCrash());
    const auto parked=[&] {
        std::vector<AircraftDraw> draws;
        planes.draws(1.f,draws);
        REQUIRE(draws.size()==1);
        CHECK_FALSE(draws.front().burnt);
        CHECK(std::abs(draws.front().origin.y-y)<.15);
    };
    parked();
    world.remove(surface);
    // Only the centre's cell is ready at first, then the whole pad unloads.
    planes.update(at, [&](auto p){return glm::distance(p,pad)<.4;});
    advance();
    parked();
    planes.update(at+glm::dvec3(1700.,0.,0.),[](auto){return false;});
    advance();
    CHECK_FALSE(planes.takeParkedCrash());
    parked();
    surface=world.addStatic(floor);
    planes.update(at,loaded);
    advance();
    CHECK_FALSE(planes.takeParkedCrash());
    REQUIRE(planes.enter(at));
    CHECK(planes.flown()->onGround());
    CHECK(std::abs(planes.flown()->precisePosition().y-y)<.15);
    // Damage and ownership remain attached to the original rigid body.
    const auto id=planes.flown()->id();
    REQUIRE(planes.leave());
    planes.update(at,[](auto){return false;});
    CHECK(planes.hit(id,phys::Aircraft::kBlastJ-1));
    CHECK_FALSE(planes.takeParkedCrash());
    planes.update(at,loaded);
    REQUIRE(planes.enter(at));
    CHECK(planes.flown()->id()==id);
    REQUIRE(planes.leave());
    CHECK(planes.hit(id,1));
    CHECK(planes.takeParkedCrash());
    CHECK_FALSE(planes.takeParkedCrash());
    world.remove(surface);
}

TEST_CASE("aircraft stands: returning from a mission debug camera preserves piloted flight" *
          doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto base=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](const auto& a){return a.military;});
    REQUIRE(base!=plan.airfields().end());
    const auto stand=gen::aircraftStand(*base);
    const auto door=gen::craftSpec(gen::Craft::Fighter).door;
    const glm::dvec2 right(-base->side.y,base->side.x);
    Play play(plan,nullptr);
    Camera camera;
    play.spawn(stand+right*double(door.x)-base->side*double(door.z),0);
    REQUIRE(settle(play,camera));
    REQUIRE(play.toggleCar());
    REQUIRE(play.flying());
    play.teleport(base->centre,camera);
    REQUIRE(settle(play,camera,true));
    REQUIRE(play.toggleFlightHold());
    const auto before=play.plane()->precisePosition();
    const auto speed=play.plane()->velocity();
    camera.place(before+glm::dvec3(0.,30.,0.));
    for (int i=0;i<210;++i) play.debugFlight(camera,tick);
    play.landFromDebugFlight(camera,true);
    play.update({}, {},tick,camera);
    REQUIRE(play.flying());
    const auto travelled=glm::distance(before,play.plane()->precisePosition());
    MESSAGE("Travel on first resumed frame "<<travelled<<" m");
    CHECK(travelled<glm::length(speed)*tick+1.);
    CHECK(glm::length(play.plane()->velocity()-speed)<2.f);
    CHECK(play.plane()->flightHold());
    CHECK_FALSE(play.plane()->crashed());
}
}
