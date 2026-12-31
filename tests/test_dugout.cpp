#include "battlefield.hpp"
#include "gen/cell.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include "stream_fixture.hpp"

#include <doctest.h>
#include <chrono>
#include <thread>

TEST_CASE("a real dug-in squad shares an open trench with a walkable ladder and room") {
    const auto& plan=plan42();
    battle::Field field(plan);
    REQUIRE(field.site());
    const auto& site=*field.site();
    battle::Host order(site.opening.seed,site.opening.warmup);
    Play play(plan,nullptr);
    field.stage(play,0.);
    int dug=0,rooms=0;
    std::optional<battle::Dugout> selected;
    for (auto& w:order.works()) {
        if (!w.complete || !w.ditch) continue;
        const auto p=site.project(w.at,order.bases());
        field.update(play,{p.x,plan.island().ground(p),p.y},0.f);
        const auto* d=field.dugout(w.id);
        if (!d) continue;
        ++dug;
        CHECK(d->shelter==w.shelter);
        CHECK(d->plate==w.plate);
        CHECK((d->seats==5 || d->seats==7));
        if (!d->shelter) continue;
        ++rooms;
        if (!selected) selected=*d;
    }
    MESSAGE(dug<<" trenches, "<<rooms<<" shelters at opening front");
    REQUIRE(rooms>0);
    REQUIRE(selected.has_value());
    const auto d=*selected;
    const auto cell=grid::cellAt(d.centre.x,d.centre.z);
    const auto* damage=play.fires().changes(cell);
    REQUIRE(damage);
    CHECK(damage->cut(glm::vec3(d.centre-glm::dvec3(grid::cellOrigin(cell).x,0,grid::cellOrigin(cell).y))));
    field.update(play,d.centre,0.f);
    auto& contacts=play.forces();
    contacts.begin();
    int guards=0;
    for (auto person:field.soldiers()) {
        if (!d.near(person.at)) continue;
        contacts.add(person);
        ++guards;
    }
    contacts.finish(play,0);
    REQUIRE(guards>0);
    const auto start=d.world({1.45f,0,-.35f});
    Camera camera;
    play.spawn({start.x,start.z},0.f);
    auto step=[&]{play.update({},{},1.f/60.f,camera);};
    for (int i=0;i<6500 && !play.settled();++i) {
        step();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(play.settled());
    const auto y=[&](glm::vec3 local) {
        const auto v=d.world(local);
        return play.world().groundBelow(v.x,v.z,float(v.y),float(v.y-10.))-d.centre.y;
    };
    CHECK(y({0,1,0})==doctest::Approx(-4.55).epsilon(.005));
    CHECK(y({-3,1,0})==doctest::Approx(-1.55).epsilon(.005));
    CHECK(y({8,1,0})==doctest::Approx(-.775).epsilon(.01));
    CHECK(y({0,-2,-1.45f})==doctest::Approx(-4.55).epsilon(.005));
    REQUIRE(play.atLadder());
    REQUIRE(play.toggleInterior());
    CHECK(play.climbing(d.key));
    for (int i=0;i<190;++i) step();
    REQUIRE(play.onGround());
    CHECK(play.firstPerson());
    CHECK(play.trench()!=nullptr);
    CHECK(d.local(camera.precisePosition()).y==doctest::Approx(-4.55+Play::kEyeHeight).epsilon(.03));
    REQUIRE(play.atLadder());
    REQUIRE(play.toggleInterior());
    for (int i=0;i<190;++i) step();
    REQUIRE(play.onGround());
    CHECK(d.local(camera.precisePosition()).y==doctest::Approx(-1.55+Play::kEyeHeight).epsilon(.04));
    CHECK_FALSE(play.climbing(d.key));
}

TEST_CASE("a dig respects angled foundations and publishes persistent rubble and excavation snapshots") {
    const auto& plan=plan42();
    const grid::CellCoord cell{0,0};
    const auto houses=gen::planCell(plan,cell);
    REQUIRE_FALSE(houses.empty());
    auto p=houses.front();
    p.type=gen::BuildingType::Victorian;
    p.footprint=gen::footprintOf(p.model());
    battle::Dugout d;
    const glm::dvec2 f(p.forward), r(f.y,-f.x);
    const auto mid=p.footprint.centre();
    const auto c=glm::dvec2(p.centre)+r*double(mid.x)+f*double(mid.y);
    d.centre={c.x,p.base,c.y};
    d.front=r;
    d.key=45;
    d.shelter=true;
    CHECK(d.intersects(c,f,glm::dvec2(p.footprint.size())*.5));
    CHECK_FALSE(d.intersects(c+f*35.,r,{2.,5.}));
    CHECK(d.intersects(c-r*5.,f,{.4,.4}));
    d.shelter=false;
    CHECK_FALSE(d.intersects(c-r*5.,f,{.4,.4}));
    fire::Scene scene;
    scene.demolish(cell,p);
    scene.excavate(cell,d,true);
    auto snapshots=scene.takeUpdates();
    REQUIRE(snapshots.size()==1);
    REQUIRE(snapshots[0]->find(p.seed));
    CHECK(snapshots[0]->find(p.seed)->stage==fire::Stage::Rubble);
    scene.excavate(cell,d,true);
    CHECK(scene.takeUpdates().empty());
    scene.excavate(cell,d,false);
    CHECK(snapshots[0]->excavations.size()==1);
    CHECK(scene.changes(cell)->excavations.empty());
    CHECK(scene.state(cell,p.seed)->stage==fire::Stage::Rubble);
}

TEST_CASE("walking into an occupied hatch returns the player to the lip until the guard clears it" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    battle::Field field(plan);
    REQUIRE(field.site());
    const auto& site=*field.site();
    battle::Host order(site.opening.seed,site.opening.warmup);
    Play play(plan,nullptr);
    field.stage(play,0.);
    for (const auto& w:order.works()) {
        if (!w.complete || !w.ditch || !w.shelter) continue;
        const auto p=site.project(w.at,order.bases());
        field.update(play,{p.x,plan.island().ground(p),p.y},0.f);
        if (!field.dugout(w.id)) continue;
        const auto d=*field.dugout(w.id);
        const auto start=d.world({1.45f,0,-.35f});
        Camera camera;
        play.spawn({start.x,start.z},0.f);
        stream_test::until([&] { play.update({},{},1.f/60.f,camera); return play.settled(); });
        REQUIRE(play.atLadder());
        auto& contact=play.forces();
        battle::Person guard{};
        guard.at=d.world({0,-4.45f,-1.35f});
        guard.key=battle::key(9,1,1,1);
        guard.ladder=d.key;
        guard.posture=battle::Posture::Climbing;
        contact.begin();
        contact.add(guard);
        contact.finish(play,0.f);
        REQUIRE_FALSE(play.atLadder());
        const auto approach=[&] {
            auto pos=d.local(play.travelPosition());
            for (int i=0;i<100 && !play.climbing(d.key);++i) {
                play.update({.move=glm::vec2(-d.right()),.walk=true},{},1.f/60.f,camera);
                const auto next=d.local(play.travelPosition());
                if (pos.x<.8f && next.x>1.f) return true;
                pos=next;
            }
            return false;
        };
        REQUIRE(approach());
        CHECK_FALSE(play.climbing(d.key));
        CHECK(d.local(play.travelPosition()).y> -1.65f);
        contact.begin();
        contact.finish(play,0.f);
        CHECK_FALSE(approach());
        CHECK(play.climbing(d.key));
        return;
    }
    FAIL("No completed shelter");
}
