#include "gen/vegetation.hpp"
#include "gen/airfield.hpp"
#include "fences.hpp"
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
    for (int site=0;site<3;++site) {
        a.military=site==1;
        a.length=site==2 ? 3200. : town::kStripLength;
        double length=0;
        for (int x=-7;x<=7;++x) for (int z=-7;z<=7;++z) {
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
        const double perimeter=2*(a.length+112.+a.width+town::kApronDepth+32.)-18.;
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
