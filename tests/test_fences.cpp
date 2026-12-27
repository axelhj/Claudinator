#include "fences.hpp"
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
    phys::World world;
    const auto yard = gen::cellColliders(plan,{-11,-3});
    const auto street = gen::cellColliders(plan,{-10,-3});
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
        if (glm::distance(gate,glm::dvec2(-2559,-711))>6.) continue;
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
            CHECK(distance()<0.);
            for (int tick=0; tick<720 && distance()<5.; ++tick) {
                car.drive({.throttle = car.forwardSpeed()<4.f ? .52f : 0.f},phys::World::kStep);
                world.step();
                car.afterStep();
                fences.update(car.position());
            }
            CHECK(distance()>=5.);
            CHECK(car.body(1.f)[1].y>.85f);
            CHECK(fences.takeKnocks().empty());
            ++exits;
        }
    }
    CHECK(exits==2);
}
