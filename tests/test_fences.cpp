#include "battle_contact.hpp"
#include "gen/vegetation.hpp"
#include "gen/airfield.hpp"
#include "fences.hpp"
#include "player.hpp"
#include "fire.hpp"
#include "cars.hpp"
#include "gen/colliders.hpp"
#include "plan.hpp"
#include "vehicle.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

namespace {

                                                                  
void floor(phys::World& w) {
    for (int cx : {-1, 0})
        for (int cz : {-1, 0}) {
            gen::CellColliders c;
            c.cell = {cx, cz};
            c.triangles = {{0, 0, 0}, {0, 0, 256}, {256, 0, 0}, {256, 0, 0}, {0, 0, 256}, {256, 0, 256}};
            w.addStatic(c);
        }
}

}              

TEST_CASE("fences: panels stand asleep, a car knocks them over and drives on") {
    phys::World w;
    floor(w);
    phys::Fences fences(w);
                                                                                           
    std::vector<gen::FencePanel> panels;
    for (int k = 0; k < 5; ++k)
        panels.push_back({{-6.0f + 2.4f * float(k), 0.0f, 30.0f}, {-3.6f + 2.4f * float(k), 0.0f, 30.0f},
                          1.0f, 0.06f, false, 0x101, glm::vec3(0.9f)});
    fences.add({0, 0}, panels);
    CHECK(fences.count() == 5);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, 0.0f}, 0.0f);

    const auto knocked = [&] {
        std::vector<phys::FenceDraw> draws;
        std::vector<phys::FenceHole> holes;
        fences.draws(car.position(), draws, holes);
        CHECK(draws.size() == holes.size());
        return draws.size();
    };
    for (int i = 0; i < 60; ++i) w.step(), car.afterStep(), fences.update(car.position());
    CHECK(knocked() == 0);                               

    for (int i = 0; i < int(5.0f / phys::World::kStep); ++i) {
        car.drive({1.0f, 0.0f, false}, phys::World::kStep);
        w.step();
        car.afterStep();
        fences.update(car.position());
    }
    MESSAGE("knocked " << knocked() << ", car at z " << car.position().z << ", " << car.forwardSpeed() << " m/s");
    CHECK(knocked() >= 1);
    CHECK(knocked() <= 3);                                                      
    CHECK(car.position().z - car.spec().length * 0.5f > panels.front().a.z);
    CHECK(car.forwardSpeed() > 8.0f);

    fences.remove({0, 0});
    CHECK(fences.count() == 0);
}

TEST_CASE("colliders: a town cell has fence panels, hedges or walls, and trunks") {
    const town::Plan& plan = plan42();
    std::size_t panels = 0, posts = 0;
    for (const grid::CellCoord c : {grid::CellCoord{-7, -4}, grid::CellCoord{-6, -4}, grid::CellCoord{-7, -3}}) {
        const gen::CellColliders col = gen::cellColliders(plan, c);
        panels += col.panels.size(), posts += col.posts.size();
        for (const gen::FencePanel& f : col.panels) {
            CHECK_FALSE(f.solid);
            CHECK(f.height > 0.3f);
        }
    }
    MESSAGE(panels << " panels, " << posts << " posts");
    CHECK(panels > 20);
    CHECK(posts > 20);
}

TEST_CASE("cars can pull out of the dirt and asphalt driveways across the cell seam") {
    const auto& plan = plan42();
    // The street network can move an entrance as the coast develops.
    // Select by material and by the actual seam crossed by the drive.
    struct Site { grid::CellCoord yard, road; Material surface; };
    for (const Site site : {Site{{-15,-2},{-14,-2},Material::DirtTrack},
                            Site{{-5,-5},{-5,-6},Material::Asphalt},
                            Site{{-6,-3},{-7,-3},Material::Asphalt}}) {
        CAPTURE(site.yard.x);
        CAPTURE(site.yard.z);
        CAPTURE(int(site.surface));
        phys::World world;
        const auto yard = gen::cellColliders(plan,site.yard);
        const auto street = gen::cellColliders(plan,site.road);
        phys::Fences fences(world);
        for (const auto* c : {&yard,&street}) {
            world.addStatic(*c);
            fences.add(c->cell,c->panels);
        }
        REQUIRE(fences.count()>0);
        world.step();
        int exits=0;
        for (const auto& home : yard.buildings) {
            const auto& d = home.drive;
            if (d.width<=0) continue;
            const auto origin = grid::cellOrigin(yard.cell);
            const auto gate = origin+glm::dvec2(home.centre+d.at(1));
            if (home.driveSurface()!=site.surface || grid::cellAt(gate.x,gate.y)!=street.cell) continue;
            CAPTURE(home.plot);
            for (const auto& parked : yard.cars) {
                const glm::vec2 at(parked.pos.x,parked.pos.z);
                if (!d.covers(at-home.centre,0.f)) continue;
                const auto start = origin+glm::dvec2(at);
                phys::Vehicle car(world,gen::carSpec(parked.model),{start.x,parked.pos.y+.15f,start.y},parked.yaw);
                const auto distance = [&] {
                    const auto p = car.position();
                    return glm::dot(glm::dvec2(p.x,p.z)-gate,glm::dvec2(d.front));
                };
                // Some homes park nose-in. Reverse out in that case.
                const glm::vec2 heading(std::sin(parked.yaw),std::cos(parked.yaw));
                const float sign=glm::dot(d.front,heading)>0 ? 1.f : -1.f;
                CHECK(distance()<0.);
                CHECK(grid::cellAt(start.x,start.y)==yard.cell);
                for (int tick=0; tick<720 && distance()<5.; ++tick) {
                    car.drive({.throttle = sign*car.forwardSpeed()<4.f ? sign*.52f : 0.f},phys::World::kStep);
                    world.step();
                    car.afterStep();
                    fences.update(car.position());
                }
                CHECK(distance()>=5.);
                CHECK(grid::cellAt(car.position().x,car.position().z)==street.cell);
                CHECK(car.body(1.f)[1].y>.85f);
                CHECK(fences.takeKnocks().empty());
                ++exits;
            }
        }
        CHECK(exits>=1);
    }
}

TEST_CASE("airport wire surrounds the pad but leaves the access road clear") {
    town::Airfield a;
    a.along={.6,.8};
    a.side={.8,-.6};
    a.centre={112.,-95.};
    for (int site=0;site<4;++site) {
        a.military=site==1;
        a.length=site==3 ? town::kHubLength : site==2 ? 3200. : town::kStripLength;
        a.width=site==3 ? town::kHubWidth : town::kStripWidth;
        double length=0;
        for (int x=-10;x<=10;++x) for (int z=-10;z<=10;++z) {
            const grid::CellCoord cell{x,z};
            std::vector<Vertex> v;
            MeshBuilder m(v);
            std::vector<gen::FencePanel> panels;
            gen::airfieldFence(m,a,cell,1,&panels);
            CHECK(v.size()==12*panels.size());
            for (const auto& p : panels) {
                length+=glm::length(p.b-p.a);
                CHECK(p.height>2.7f);
                CHECK((p.windowId&15u)==unsigned(gen::FencePattern::ChainLink));
                const auto mid=a.local(grid::cellOrigin(cell)+glm::dvec2(p.a.x+p.b.x,p.a.z+p.b.z)*.5);
                CHECK_FALSE(a.paved(a.at(mid.x,mid.y)));
                CHECK_FALSE((mid.y>a.apronTo() && std::abs(mid.x-town::kGateU)<9.));
            }
        }
        const double span=a.widebodyAirport() ? 2.*(town::hub::halfLength+town::kPadEnd-4.) :
                          a.width+a.apronDepth()+32.;
        const double perimeter=2.*(a.length+112.+span)-18.;
        CHECK(length==doctest::Approx(site==0 ? 0. : perimeter).epsilon(.00001));
    }
}

TEST_CASE("roadside shrubs stay off airport entrances and aprons") {
    const auto& plan=plan42();
    for (const auto& a : plan.airfields()) {
        if (!a.military && !town::largeAirport(a)) continue;
        const auto gate=a.at(town::kGateU,a.apronTo()+11.);
        const auto cell=grid::cellAt(gate.x,gate.y);
        const auto plants=gen::plantCell(plan,cell,1);
        for (const auto& group : plants.groups) {
            if (group.model<gen::Model::BushA || group.model>gen::Model::PalmettoB) continue;
            for (auto k=group.first;k<group.first+group.count;++k) {
                const auto p=plants.data[k].pos;
                CHECK_FALSE(a.covers(grid::cellOrigin(cell)+glm::dvec2(p.x,p.z)));
            }
        }
    }
}

TEST_CASE("dropped bomb knocks down fence panels and wakes parked cars within its radius") {
    phys::World w;
    floor(w);
    phys::Fences fences(w);
    gen::CellColliders cell{};
    for (float z:{5.f,15.f,31.f}) {
        cell.cars.push_back({gen::Model::Sedan,{10,.03f,z}});
        cell.panels.push_back({{13.f,0.f,z},{15.f,0.f,z},1.f,.06f,false,0x101,glm::vec3(.9f)});
    }
    Cars cars(w);
    cars.addCell(cell);
    fences.add({},cell.panels);
    cars.wakeInBlast({10,0,10},20.f);
    std::vector<phys::Vehicle*> vs;
    cars.vehicles(vs);
    CHECK(vs.size()==2);
    fences.blast({10,0,10},20.f);
    for (int i=0;i<10;++i) w.step(),fences.update({10,0,10});
    CHECK(fences.takeKnocks().size()==2);
    cars.update({950,10,1100});
    CHECK_FALSE(cars.enter({10,0,5}));
    CHECK(cars.enter({10,0,31}));
}

TEST_CASE("battle fences: an infantry crossing breaks one sleeping panel and the hole survives streaming") {
    phys::World world;
    floor(world);
    phys::Fences fences(world);
    const std::vector<gen::FencePanel> panels = {
        {{9,0,20}, {11,0,20}}, {{12,0,20}, {14,0,20}}, {{9,4,20}, {11,4,20}}
    };
    fences.add({}, panels);
    battle::Contact forces(world);
    battle::Person soldier{battle::Kind::Infantry, {10.,0.,19.3}, 0,1,0,true,battle::key(9,1,9,1)};
    const auto move = [&](double z) {
        soldier.at.z = z;
        forces.begin();
        forces.add(soldier);
        forces.pushFences(fences);
    };
    move(19.3);
    CHECK(fences.takeKnocks().empty());
    move(20.7); // neither endpoint touches the fence
    REQUIRE(fences.takeKnocks().size() == 1);
    move(25.);
    CHECK(fences.takeKnocks().empty());

    // Unload while the panel is still moving. It should finish falling
    // under normal physics and retain its final pose on the next visit.
    fences.remove({});
    fences.add({}, panels);
    const glm::vec3 eye(10,0,20);
    for (int i = 0; i < 120; ++i) {
        world.step();
        fences.update(eye);
    }
    std::vector<phys::FenceDraw> pieces;
    std::vector<phys::FenceHole> holes;
    fences.draws(eye, pieces, holes);
    REQUIRE(holes.size() == 1);
    CHECK(holes[0].a == glm::dvec3(9,0,20));
    REQUIRE(pieces.size() == 1);
    CHECK(pieces[0].origin.z > 20.2);
    CHECK(std::abs(pieces[0].rot[1].y) < .5f);
    const auto fallen = pieces[0].origin;
    fences.remove({});
    fences.add({}, panels);
    pieces.clear();
    holes.clear();
    fences.draws(eye, pieces, holes);
    REQUIRE(pieces.size() == 1);
    CHECK(glm::distance(pieces[0].origin, fallen) < .001);
    CHECK(fences.takeKnocks().empty());
}

TEST_CASE("battle fences: the front corners of moving vehicles knock down panels once") {
    for (const auto kind : {MilitaryKind::Transport, MilitaryKind::Tank}) {
        CAPTURE(kind);
        phys::World world;
        phys::Fences fences(world);
        fences.add({}, {{{18.9f,0,20}, {19.4f,0,20}}, {{20.6f,0,20}, {21.1f,0,20}},
                        {{22.5f,0,20}, {24,0,20}}});
        battle::Contact forces(world);
        MilitaryDraw unit{kind, {20.,0.,15.4}, 0};
        unit.key = battle::key(9,1,14);
        const auto move = [&](double z) {
            unit.at.z = z;
            forces.begin();
            forces.add(unit);
            forces.pushFences(fences);
        };
        move(15.4);
        CHECK(fences.takeKnocks().empty());
        move(17.);
        CHECK(fences.takeKnocks().size() == 2);
        move(18.);
        CHECK(fences.takeKnocks().empty());
    }
}

TEST_CASE("battle fences: passengers, parked wrecks and teleports leave panels alone") {
    phys::World world;
    phys::Fences fences(world);
    fences.add({}, {{{9,0,20}, {11,0,20}}});
    battle::Contact forces(world);
    battle::Person soldier{battle::Kind::Infantry, {10,0,10},0,1,0,true,battle::key(9,1,9,1)};
    battle::Person passenger{battle::Kind::Crew, {10,0,19},0,1,0,false,battle::key(9,1,14,1),battle::Posture::Seated};
    MilitaryDraw wreck{MilitaryKind::Tank, {10,0,16}, 0};
    wreck.key = battle::key(9,1,12);
    wreck.wreck = true;
    for (int i = 0; i < 2; ++i) {
        forces.begin();
        forces.add(soldier);
        forces.add(passenger);
        forces.add(wreck);
        forces.pushFences(fences);
        soldier.at.z += 20.;
        passenger.at.z += 2.;
        wreck.at.z += 2.;
    }
    CHECK(fences.takeKnocks().empty());
}

TEST_CASE("fences: sprinting stops at a panel but a shot takes the frame with it") {
    phys::World world;
    floor(world);
    phys::Fences fences(world);
    const auto id=gen::fenceId(gen::FencePattern::Picket,1.3f);
    fences.add({0,0},{{{1,0,6},{3.4f,0,6},1.3f,.06f,false,id}});
    phys::Player player(world,{2,.02,1});
    for (int i=0;i<240;++i) {
        player.step({.move={0,1},.sprint=true},phys::World::kStep);
        world.step();
        fences.update(player.feet());
    }
    CHECK(player.feet().z>5.f);
    CHECK(player.feet().z<5.8f);
    CHECK(fences.takeKnocks().empty());
    JPH::BodyID panel;
    glm::vec3 hit;
    REQUIRE(world.castRay({2,1,1},{0,0,1},10,panel,hit));
    CHECK(fences.shoot(panel,{0,0,1}));
    CHECK(fences.takeKnocks().size()==1);
    for (int i=0;i<90;++i) world.step();
    std::vector<phys::FenceDraw> draws;
    std::vector<phys::FenceHole> holes;
    fences.draws(player.feet(),draws,holes);
    REQUIRE(draws.size()==1);
    CHECK(holes.size()==1);
    CHECK(glm::length(draws.front().origin-glm::dvec3(2.2,.69,6))>.4);
    const auto mesh=gen::fencePanelMesh(2.4f,1.3f,id|0x80000000u,glm::vec3(1));
    CHECK(mesh.size()>=12+2*30);
    for (auto& v:mesh) CHECK((v.windowId&0x80000000u)!=0u);
}

TEST_CASE("fences: hedges and wood burn away across streams while wire and iron survive") {
    phys::World world;
    phys::Fences fences(world);
    std::vector<fx::Source> smoke;
    using S=gen::FenceStyle;
    for (S style : {S::Picket,S::PostRail,S::Board,S::Hedge,S::Iron,S::ChainLink}) {
        const grid::CellCoord cell{0,0};
        std::vector<gen::FencePanel> panel,hedge;
        const auto mesh=[&](const fire::Cell* damage,std::vector<gen::FencePanel>* sink) {
            std::vector<Vertex> v;
            MeshBuilder m(v);
            gen::fenceRun(m,{{1,2},{3,2}},{.style=style},[](glm::vec2){return 0.f;},1,sink,damage);
            return v.size();
        };
        REQUIRE(mesh(nullptr,style==S::Hedge?&hedge:&panel)>0);
        const auto ray=[&] {
            JPH::BodyID body;
            glm::vec3 hit;
            return world.castRay({2,.55f,1},{0,0,1},2,body,hit);
        };
        const bool burns=style!=S::Iron && style!=S::ChainLink;
        fences.add(cell,panel,hedge);
        REQUIRE(ray());
        fire::Scene damage;
        fences.ignite({1.12,.55,2},.35f);
        fences.updateFire(4.f,damage);
        smoke.clear();
        fences.fires(smoke);
        CHECK(smoke.size()==std::size_t(burns));
        if (burns) CHECK(smoke.front().fire>.52f);
        fences.updateFire(17.f,damage);
        CHECK(ray()==!burns);
        fences.remove(cell);
        fences.add(cell,panel,hedge,damage.changes(cell));
        CHECK(ray()==!burns);
        CHECK((mesh(damage.changes(cell),nullptr)==0)==burns);
        fences.remove(cell);
    }
}
