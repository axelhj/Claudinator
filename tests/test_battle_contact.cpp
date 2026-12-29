#include "battlefield.hpp"
#include "campaign.hpp"
#include "play.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <chrono>
#include <thread>

using namespace battle;

TEST_CASE("battle applies player losses to the actual roster, even during a simultaneous turn") {
    Host h;
    const auto present=[&](int side,int group,int id) {
        return std::any_of(h.units().begin(),h.units().end(),[&](const Unit& u) {
            if (u.side!=side || u.group!=group) return false;
            return u.id==id || (u.crew&seat(id));
        });
    };
    REQUIRE(present(1,9,3));
    REQUIRE(present(2,14,5));
    for (int repeat=0;repeat<2;++repeat) {
        h.remove(key(9,1,9,3));
        h.remove(key(9,2,14,5));
        h.remove(key(9,2,12));
    }
    for (double step:{0.,4.,90.,335.}) {
        h.advance(step);
        CHECK_FALSE(present(1,9,3));
        CHECK_FALSE(present(2,14,5));
        CHECK_FALSE(present(2,12,1));
        CHECK(present(1,9,2));
    }
}

TEST_CASE("battle field seats actual passengers, preserves casualties and unlists the dead") {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    Field field(plan);
    REQUIRE(field.site());
    const auto site=*field.site();
    const auto near=glm::dvec3(site.approach.x,plan.island().ground(site.approach),site.approach.y);
    field.stage(play,0.);
    field.update(play,near,0);
    const auto count=[&](Posture posture) {
        return std::count_if(field.soldiers().begin(),field.soldiers().end(),
                             [&](auto& p){return p.posture==posture;});
    };
    REQUIRE(count(Posture::Seated)==20);
    const auto rider=*std::find_if(field.soldiers().begin(),field.soldiers().end(),
                                 [](auto& p){return p.posture==Posture::Seated;});
    REQUIRE(count(Posture::Standing)>0);
    auto person=*std::find_if(field.soldiers().begin(),field.soldiers().end(),
                              [](auto& p){return p.posture==Posture::Standing;});
    auto& contacts=play.forces();
    auto passenger=rider;
    contacts.add(passenger);
    contacts.add(person);
    const auto& pistol=weapons::spec(weapons::Id::Pistol);
    contacts.hit(passenger.key,pistol,false);
    CHECK(contacts.health(passenger.key)==doctest::Approx(.6));
    CHECK(contacts.hostile(passenger.side));
    CHECK_FALSE(contacts.hostile(3-passenger.side));
    contacts.hit(passenger.key,weapons::spec(weapons::Id::Machine),false);
    contacts.hit(person.key,weapons::spec(weapons::Id::Machine),false);
    std::vector<MapUnit> before,after;
    REQUIRE(field.mapUnits(site.centre,before));
    field.update(play,near,0.f);
    REQUIRE(field.mapUnits(site.centre,after));
    CHECK(after.size()+1==before.size()); // Passengers share the truck's marker.
    CHECK(count(Posture::Seated)==19);
    CHECK(count(Posture::Fallen)==2);
    field.update(play,near+glm::dvec3(5000,0,5000),0.f);
    CHECK(count(Posture::Fallen)==0);
    field.stage(play,2.);
    field.update(play,near,0.f);
    CHECK(count(Posture::Seated)==19);
    CHECK(count(Posture::Fallen)==2);
    field.stage(play,650.);
    field.update(play,near,0.f);
    CHECK(count(Posture::Fallen)>15);
    Host h;
    auto dug=std::find_if(h.units().begin(),h.units().end(),[](auto& u){return u.dug && u.id;});
    REQUIRE(dug!=h.units().end());
    REQUIRE(dug->work>0);
    const auto where=site.project(h.works().at(dug->work-1).at,h.bases());
    Field defence(plan);
    defence.stage(play,0.);
    defence.update(play,{where.x,plan.island().ground(where),where.y},0.f);
    const auto* position=defence.dugout(dug->work);
    REQUIRE(position);
    CHECK(std::any_of(defence.soldiers().begin(),defence.soldiers().end(),[&](const auto& p) {
        const auto local=position->local(p.at);
        return std::abs(local.x)<10 && std::abs(local.z)<1 && local.y<-.4f &&
               (p.posture==Posture::Crouching || p.posture==Posture::Standing);
    }));
}

TEST_CASE("battle contacts physically stop a walking player without yielding to them") {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    auto& world=play.world();
    gen::CellColliders floor;
    floor.boxes.push_back({{45,-.5f,45},{20,.5f,20}});
    world.addStatic(floor);
    auto& contact=play.forces();
    Person soldier{Kind::Infantry,{40,0,40},0,1,0,false,key(9,1,9,1)};
    MilitaryDraw tank{MilitaryKind::Tank,{47,0,40},0};
    tank.key=key(9,1,12);
    MilitaryDraw truck{MilitaryKind::Transport,{55,0,40},0};
    truck.key=key(9,1,14);
    contact.begin();
    contact.add(soldier);
    contact.add(tank);
    contact.add(truck);
    contact.finish(play,0);
    for (float x:{40.f,47.f,55.f}) {
        phys::Player walker(world,{x,.06,47.});
        for (int i=0;i<190;++i) {
            walker.step({.move={0,-1}},phys::World::kStep);
            world.step();
        }
        CAPTURE(x);
        CHECK(walker.position().z>40.25);
        CHECK(walker.position().z<46.);
        JPH::BodyID hit;
        glm::vec3 at;
        REQUIRE(world.castRay({x,1,48},{0,0,-1},12,hit,at));
        CHECK((world.userData(hit)&phys::tag::kKind)==phys::tag::kMilitary);
        CHECK(world.bodies().GetMotionType(hit)==JPH::EMotionType::Kinematic);
    }
    contact.begin();
    contact.finish(play,0);
    JPH::BodyID hit;
    glm::vec3 at;
    CHECK_FALSE(world.castRay({40,1,48},{0,0,-1},12,hit,at));
}

TEST_CASE("battle warns harmlessly, then reacts to real weapon hits, with cover and separate tank rounds" *
          doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto base=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](auto& a){return a.military;});
    REQUIRE(base!=plan.airfields().end());
    Play play(plan,nullptr);
    Camera camera;
    play.spawn(base->at(310.,0.),0.f);
    for (int i=0;i<6000 && !play.settled();++i) {
        play.update({}, {},1.f/60.f,camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(play.settled());
    const glm::dvec3 feet(play.focus());
    const glm::dvec3 f(base->along.x,0,base->along.y);
    const glm::dvec3 r(f.z,0,-f.x);
    Person soldier{Kind::Infantry,feet+f*16.,0,1,0,false,key(9,1,9,6)};
    auto& c=play.forces();
    MilitaryDraw tank{MilitaryKind::Tank,feet+f*48.+r*7.,0};
    tank.key=key(9,1,12);
    const auto tick=[&](int n,bool tankOnly=false) {
        for (int i=0;i<n;++i) {
            c.begin();
            if (!tankOnly) c.add(soldier);
            c.add(tank);
            c.finish(play,.05f);
        }
    };
    tick(25);
    auto warnings=play.takeHostileShots();
    REQUIRE(warnings.size()==1);
    CHECK(warnings.front().dir.y<0);
    REQUIRE_FALSE(play.particles().empty());
    CHECK(c.isPerson(soldier.key));
    CHECK_FALSE(c.isPerson(tank.key));
    for (const auto& p:play.particles()) CHECK(p.kind!=fx::Kind::Blood);
    CHECK(play.health()==1.f);
    CHECK(play.detonations().empty());
    camera.place(feet+glm::dvec3(0,1.4,0));
    camera.lookAt(soldier.at+glm::dvec3(0,1.2,0));
    play.setAiming(true);
    REQUIRE(play.shoot(camera));
    REQUIRE(c.hostile(1));
    CHECK(c.health(soldier.key)==doctest::Approx(.6f));
    CHECK(std::any_of(play.particles().begin(),play.particles().end(),
                      [](auto& p){return p.kind==fx::Kind::Blood;}));
    gen::CellColliders wall;
    wall.cell=grid::cellAt(feet.x,feet.z);
    const auto o=grid::cellOrigin(wall.cell);
    wall.boxes.push_back({glm::vec3(feet+f*6.-glm::dvec3(o.x,-2,o.y)),{8,2,.3f},glm::vec2(base->along)});
    auto shield=play.world().addStatic(wall);
    tick(38);
    CHECK(play.health()==1.f);
    CHECK(play.detonations().empty());
    play.world().remove(shield);
    tick(9);
    CHECK(play.health()<1.f);
    REQUIRE_FALSE(play.takeHostileShots().empty());
    const auto before=play.health();
    tick(18,true);
    CHECK_FALSE(play.detonations().empty());
    CHECK(play.health()<before);
}

TEST_CASE("battle casualties cannot return from a prefetched worker snapshot" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    auto site=battle::locate(plan);
    REQUIRE(site);
    Workers worker(1);
    Field f(plan,site,&worker,0.);
    const auto at=site->centre;
    const auto eye=glm::dvec3(at.x,plan.island().ground(at)+2.,at.y);
    const auto drain=[&] {
        const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        while (worker.busy() && std::chrono::steady_clock::now()<limit)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        REQUIRE(worker.busy()==0);
    };
    f.update(play,eye,.05f);
    drain();
    f.update(play,eye,.05f);
    auto it=std::find_if(f.soldiers().begin(),f.soldiers().end(),
                         [](auto& p){return p.posture==Posture::Seated;});
    REQUIRE(it!=f.soldiers().end());
    Person seat=*it;
    play.forces().add(seat);
    CHECK(play.forces().isPerson(seat.key));
    play.forces().hit(seat.key,weapons::spec(weapons::Id::Machine),false);
    drain();
    for (int i=0;i<36;++i) {
        f.update(play,eye,.1f);
        drain();
        CHECK(std::count_if(f.soldiers().begin(),f.soldiers().end(),[&](auto& p) {
            return p.key==seat.key && p.posture==Posture::Fallen;})==1);
        CHECK(std::none_of(f.soldiers().begin(),f.soldiers().end(),[&](auto& p) {
            return p.key==seat.key && p.posture==Posture::Seated;}));
    }
}

TEST_CASE("battle a moving car runs over exposed troops without hitting an immovable wall") {
    phys::World world;
    gen::CellColliders floor;
    floor.boxes.push_back({{45,-.5f,45},{20,.5f,20}});
    world.addStatic(floor);
    Contact contact(world);
    Person soldier{Kind::Infantry,{40,0,40},0,1,0,false,key(9,1,9,1)};
    bool player=true,slow=false;
    SUBCASE("standing soldier") {}
    SUBCASE("crouching soldier") { soldier.posture=Posture::Crouching; }
    SUBCASE("a traffic strike is not blamed on the player") { player=false; }
    SUBCASE("walking speed contact remains solid") { slow=true; }
    contact.add(soldier);
    phys::Vehicle car(world,gen::carSpec(gen::Model::Sedan),{40,.3,35},0.f);
    world.bodies().SetLinearVelocity(car.id(),{0,0,slow ? 3.f : 19.f});
    for (int i=0;i<(slow ? 100 : 30);++i) {
        car.drive({},phys::World::kStep);
        world.step();
        contact.runOver(player ? car.id() : JPH::BodyID());
        car.afterStep();
    }
    const auto lost=contact.takeLosses(9);
    CHECK(lost.size()==(slow ? 0u : 1u));
    CHECK(contact.hostile(1)==(player && !slow));
    CHECK(contact.health(soldier.key)==(slow ? 1.f : 0.f));
    CHECK(contact.takeLosses(9).empty());
    if (slow) CHECK(car.position().z<40);
    else {
        CHECK(car.position().z>42);
        CHECK(car.forwardSpeed()>14.f);
        contact.add(soldier);
        JPH::BodyID id;
        glm::vec3 point;
        CHECK_FALSE(world.castRay({37,1,40},{1,0,0},6,id,point));
    }
}

TEST_CASE("battle jet loss removes the airframe alone, including during a live sortie") {
    Host host(9,0);
    for (int i=0;i<650 && !host.ended();++i) {
        const auto flying=std::find_if(host.units().begin(),host.units().end(),
            [](const Unit& u){return u.kind==Kind::Jet && u.flying;});
        if (flying==host.units().end()) { host.advance(host.untilImpact()); continue; }
        const int side=flying->side;
        const auto count=[&](bool plane) {
            return std::count_if(host.units().begin(),host.units().end(),[&](const Unit& u) {
                return u.side==side && u.group==3 && (u.kind==Kind::Jet)==plane;
            });
        };
        const auto people=count(false);
        REQUIRE(people>0);
        host.remove(flying->identity(9));
        CHECK(count(true)==0);
        CHECK(count(false)==people);
        host.advance(130.);
        CHECK(count(true)==0);
        return;
    }
    FAIL("no active fighter found");
}

TEST_CASE("battle fire follows moving troops and fighters, damages them and retires with the front") {
    Play play(plan42(),nullptr);
    auto& c=play.forces();
    const auto jet=key(9,2,3);
    Person soldier{Kind::Infantry,{40,0,40},0,1,0,false,key(9,1,9,1)};
    const auto add=[&](double z) {
        c.begin();
        soldier.at.z=z;
        c.add(soldier);
        c.addJet(jet,{80,10,z},0.f);
        c.finish(play,.05f);
    };
    add(40);
    JPH::BodyID id;
    glm::dvec3 point;
    REQUIRE(play.world().sweepRound({84,16,39},{84,9,39},{},id,point));
    CHECK(Key(play.world().userData(id))==jet);
    c.hit(soldier.key,weapons::spec(weapons::Id::Flame),true);
    c.heat({80,12,35},1.95f);
    add(43);
    std::vector<fx::Source> out;
    c.fires(out);
    REQUIRE(out.size()==2);
    for (auto& s:out) {
        CHECK(s.fire>.5f);
        CHECK(s.smoke>0.f);
        CHECK(s.at.z==doctest::Approx(s.at.x<60. ? 43. : 38.2));
    }
    CHECK(c.hostile(1));
    CHECK_FALSE(c.hostile(2));
    for (int i=0;i<43;++i) add(43);
    CHECK(c.health(soldier.key)==0.f);
    CHECK(c.health(jet)>0.f);
    CHECK(c.health(jet)<1.f);
    CHECK(c.takeLosses(9)==std::vector<Key>{soldier.key});
    soldier.posture=Posture::Fallen;
    add(44);
    out.clear();
    c.fires(out);
    REQUIRE(out.size()==2);
    for (auto& s:out) if (s.at.x<60.) CHECK(s.at.y<.3);
    for (int i=0;i<72;++i) add(45);
    CHECK(c.takeLosses(9)==std::vector<Key>{jet});
    c.retire(9);
    out.clear();
    c.fires(out);
    CHECK(out.empty());
    CHECK(c.health(jet)==1.f);
}
