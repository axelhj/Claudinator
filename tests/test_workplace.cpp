#include "gen/interior.hpp"
#include "gen/cell.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include <doctest.h>
#include <chrono>
#include <thread>

using gen::BuildingType;

TEST_CASE("workplaces have usable entrances and connected production floors") {
    const auto& plan = plan42();
    for (const auto type : {BuildingType::Warehouse, BuildingType::Flex, BuildingType::Civic}) {
        int found = 0;
        for (const auto& plot : plan.plots()) {
            if (plot.civic != (type == BuildingType::Civic) || plot.flex != (type == BuildingType::Flex)) continue;
            if (type == BuildingType::Warehouse && plot.zone != grid::Zone::Industrial) continue;
            const auto cell = grid::cellAt(plot.centre.x, plot.centre.y);
            for (const auto& b : gen::planCell(plan, cell)) {
                if (b.type != type || b.fuel) continue;
                auto p = gen::interiorPlan(b, grid::cellOrigin(cell));
                REQUIRE(p);
                if (type == BuildingType::Warehouse && (found == 0) != (p->hall->officeFace < 0)) continue;
                const auto entrance = p->world({p->door.x, 0, b.footprint.max.y + .85f});
                MESSAGE("Workplace ", int(type), " at ", entrance.x, ", ", entrance.z);
                Play play(plan, nullptr);
                Camera camera;
                play.spawn({entrance.x, entrance.z}, std::atan2(-p->front.x, p->front.y));
                constexpr float dt = 1.0f / 60.0f;
                for (int i = 0; i < 5000 && !play.settled(); ++i) {
                    play.update({}, {}, dt, camera);
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                }
                REQUIRE(play.settled());
                const auto go = [&](glm::vec2 dir, float distance) {
                    const auto start = play.drawnFeet();
                    for (int frame = 0; frame < 300; ++frame) {
                        play.update({.move = dir, .walk = true}, {}, dt, camera);
                        const auto d = play.drawnFeet() - start;
                        if (glm::dot(dir, glm::vec2(d.x, d.z)) > distance) break;
                    }
                    for (int frame = 0; frame < 20; ++frame) play.update({}, {}, dt, camera);
                };
                const float depth = p->hall && p->hall->officeFace > 0 && !p->hall->workshop
                    ? p->door.z - p->hall->opening.z : 1.6f;
                go(-p->front, b.footprint.max.y + .75f + depth - p->door.z);
                const auto at = p->local(play.drawnFeet());
                INFO("Local " << at.x << ", " << at.y << ", " << at.z << " door " << p->door.x << ", " << p->door.y << ", " << p->door.z);
                REQUIRE(play.insideBuilding());
                REQUIRE(play.interior()->seed == p->seed);
                CHECK(at.z < p->door.z - .8f);
                if (p->hall && p->hall->officeFace >= 0) {
                    const auto& h = *p->hall;
                    if (h.officeFace == 2) go(-p->front, at.z - h.opening.z + 1.5f);
                    else {
                        const float side = h.officeFace == 1 ? 1.f : -1.f;
                        go(side * glm::vec2(p->front.y, -p->front.x), std::abs(at.x - h.opening.x) + 1.5f);
                    }
                    const auto point = p->local(play.drawnFeet());
                    INFO("Local " << point.x << ", " << point.z << " opening " << h.opening.x << ", " << h.opening.z);
                    CHECK(play.insideBuilding());
                    CHECK(glm::all(glm::greaterThan(glm::vec2(point.x, point.z), h.bounds.min)));
                    CHECK(glm::all(glm::lessThan(glm::vec2(point.x, point.z), h.bounds.max)));
                }
                ++found;
                break;
            }
            if (found == (type == BuildingType::Warehouse ? 2 : 1)) break;
        }
        CAPTURE(int(type));
        CHECK(found == (type == BuildingType::Warehouse ? 2 : 1));
    }
}
