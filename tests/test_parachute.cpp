#include "gen/airfield.hpp"
#include "gen/weapon.hpp"
#include "parachute_draw.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include <doctest.h>
#include <chrono>
#include <thread>

namespace {
using phys::Descent;
using Phase=Descent::Phase;
constexpr float dt=phys::World::kStep;
TEST_CASE("a parachute needs a manual pull, opens faster in a fast airstream and cuts once") {
    for (const float launch : {40.f,135.f,850.f}) {
        CAPTURE(launch);
        Descent d;
        glm::vec3 v(0,0,-launch);
        d.begin(v,{0,0,-1});
        d.pull({});
        for (int tick=1;tick<90;++tick) v=d.advance(v,{},dt);
        CHECK(d.phase==Phase::Queued);
        CHECK(d.fill==0.f);
        CHECK(v.z<0.f);
        v=d.advance(v,{},dt);
        CHECK(d.tumble()<.001f);
        REQUIRE(d.phase==Phase::Opening);
        int ticks=1;
        while (d.phase==Phase::Opening && ticks<120) {
            v=d.advance(v,{},dt);
            ++ticks;
        }
        MESSAGE("aircraft speed ",launch," m/s, canopy filled in ",ticks*dt," s");
        CHECK(ticks>=30);
        CHECK(ticks<=60);
        if (launch==40.f) CHECK(ticks==60);
        if (launch==850.f) CHECK(ticks==30);
        REQUIRE(d.phase==Phase::Gliding);
        for (int i=0;i<120;++i) v=d.advance(v,{},dt);
        CHECK(v.y==doctest::Approx(-5.f).epsilon(.005));
        CHECK(v.z==doctest::Approx(-10.5f).epsilon(.005));
        d.pull({100,500,130});
        REQUIRE(d.phase==Phase::Cut);
        d.pull({});
        for (int i=0;i<120;++i) v=d.advance(v,{},dt);
        CHECK(v.y < -20.f);
        CHECK(d.fill==0.f);
        CHECK(d.harness()==0.f);
        CHECK(d.phase==Phase::Cut);
    }
}

TEST_CASE("a stable skydive continues indefinitely until F, and every steering input descends") {
    Descent d;
    glm::vec3 v(0,0,-152);
    d.begin(v,{0,0,-1});
    for (int i=0;i<1000;++i) v=d.advance(v,{},dt);
    CHECK(v.y < -50.f);
    CHECK(v.y > -56.f);
    CHECK(d.phase==Phase::Falling);
    d.pull({});
    for (int i=0;i<180;++i) v=d.advance(v,{},dt);
    REQUIRE(d.phase==Phase::Gliding);
    for (float turn:{1.f,-1.f}) for (float pitch:{-1.f,1.f}) {
        auto wing=d;
        auto move=v;
        for (int i=0;i<105;++i) {
            move=wing.advance(move,{turn,pitch},dt);
            CHECK(move.y<0.f);
        }
        CHECK(wing.yaw*turn>1.5f);
        CHECK(move.x*turn>1.f);
        if (pitch>0) CHECK(move.y < -8.f);
        else CHECK(move.y > -4.f);
    }
}

TEST_CASE("ram-air wing, straps, suspension line and toggle meshes are finite") {
    using V=weapons::Visual;
    for (const auto part:{V::Canopy,V::Harness,V::Line,V::Riser,V::Toggle}) {
        const auto mesh=gen::weaponParts(weapons::Id::Count,part).body;
        REQUIRE_FALSE(mesh.empty());
        for (const auto& v:mesh) {
            CHECK(std::isfinite(glm::length(v.pos)));
            CHECK(glm::length(v.normal)>.99f);
        }
    }
}

bool settle(Play& play, Camera& camera) {
    for (int i=0; i<6000 && !play.settled(); ++i) {
        play.update({}, {}, dt,camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return play.settled();
}

void jump(bool military,bool sea,bool cut) {
    CAPTURE(military); CAPTURE(sea); CAPTURE(cut);
    const auto& plan=plan42();
    const auto field=std::find_if(plan.airfields().begin(),plan.airfields().end(),[&](const auto& a) {
        return military ? a.military : town::largeAirport(a) && !a.military;
    });
    REQUIRE(field!=plan.airfields().end());
    const People people(plan.seed());
    Play play(plan,&people);
    Camera camera;
    const auto stand=gen::aircraftStand(*field,military ? 0 : 1);
    const auto kind=military ? gen::Craft::Fighter : gen::Craft::Jet;
    const auto door=gen::craftSpec(kind).door;
    const glm::dvec2 right(-field->side.y,field->side.x);
    play.spawn(stand+right*double(door.x)-field->side*double(door.z),0);
    REQUIRE(settle(play,camera));
    REQUIRE(play.toggleCar());
    REQUIRE(play.plane());
    REQUIRE(play.plane()->craft()==kind);
    const auto& island=plan.island();
    const auto site=sea ? glm::mix(island.straitMain(),island.straitFar(),.5) : field->centre+field->side*315.;
    play.teleport(site,camera);
    // Map travel resumes once the pilot has control. The aircraft keeps
    // moving into new cells and can outrun background loading.
    for (int i=0;i<6000 && !play.controllable();++i) {
        play.update({}, {},dt,camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(play.controllable());
    REQUIRE(play.flying());
    REQUIRE(play.plane()->altitude()>100);
    const auto at=play.plane()->precisePosition();
    CHECK(glm::distance(site,glm::dvec2(at.x,at.z))<5.);
    REQUIRE(play.toggleCar());
    REQUIRE_FALSE(play.flying());
    REQUIRE(play.descent().active());
    CHECK(play.speed()>85.f);
    for (int tick=0;tick<105;++tick) play.update({}, {},dt,camera);
    REQUIRE(play.descent().phase==Phase::Falling);
    REQUIRE(play.toggleCar());
    for (int tick=0;tick<80;++tick) play.update({}, {},dt,camera);
    REQUIRE(play.descent().phase==Phase::Gliding);
    CHECK(play.speed()<14.f);
    glm::dvec3 feet;
    std::vector<glm::mat4> joints;
    CHECK(play.body(feet,joints));
    CHECK_FALSE(joints.empty());
    std::vector<weapons::Draw> props;
    play.weaponDraws(camera,props,true);
    CHECK(std::count_if(props.begin(),props.end(),[](auto& p){return p.visual==weapons::Visual::Canopy;})==1);
    CHECK(std::count_if(props.begin(),props.end(),[](auto& p){return p.visual==weapons::Visual::Line;})>=20);
    if (cut) {
        REQUIRE(play.toggleCar());
        REQUIRE(play.descent().phase==Phase::Cut);
    }
    for (int i=0;i<9000 && play.descent().active();++i) {
        play.update({.move={0,sea && play.drawnFeet().y>12.f ? 0.f : -1.f}}, {},dt,camera);
        if (i%24==0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CAPTURE(play.descent().elapsed);
    CHECK_FALSE(play.descent().active());
    MESSAGE("arrival at height ",play.drawnFeet().y," m, health ",play.health()," swimming ",play.swimming());
    if (cut) {
        CHECK(play.deaths()==1);
        return;
    }
    CHECK(play.health()==1.f);
    if (sea) {
        REQUIRE(play.swimming());
        const auto old=play.drawnFeet();
        for (int i=0;i<90;++i) play.update({.move={0,1},.sprint=true}, {},dt,camera);
        CHECK(play.drawnFeet().z>old.z+3.f);
        CHECK(play.controllable());
        CHECK(play.health()==1.f);
    } else {
        CHECK(play.onGround());
        CHECK(play.onFoot());
    }
}

TEST_CASE("fighter ejection to sea, flare and swim") { jump(true,true,false); }
TEST_CASE("civilian jet jump and land") { jump(false,false,false); }
TEST_CASE("high cut over the sea inflicts impact damage") { jump(true,true,true); }
}
