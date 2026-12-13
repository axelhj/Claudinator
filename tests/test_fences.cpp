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
