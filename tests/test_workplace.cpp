#include "gen/interior.hpp"
#include "gen/office_floor.hpp"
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

TEST_CASE("tower lobbies leave the lift clear and stair spines bridge the slab opening") {
    using namespace gen;
    int spines = 0;
    for (int seed = 0; seed < 32; ++seed) {
        CAPTURE(seed);
        Placement tower;
        tower.type = BuildingType::HighRise;
        tower.seed = seed;
        const float span = seed % 2 ? 7.55f : 20.f;
        tower.lot = {{-span, -span}, {span, span}};
        const auto p = *interiorPlan(tower, {0, 0});
        const auto ground = interiorLayout(p, 0);
        REQUIRE(ground.rooms.size() == 1);
        CHECK(ground.rooms.front().use == RoomUse::Lobby);
        REQUIRE(p.shaft);
        const auto a = p.liftAt(0);
        int furniture = 0;
        for (const auto& part : ground.parts) {
            if (!part.solid) continue;
            ++furniture;
            CHECK((part.lo.x > a.x + .6f || part.hi.x < a.x - .6f ||
                   part.lo.z > a.z + .6f || part.hi.z < a.z - .6f));
        }
        CHECK(furniture > 0);
        if (!p.switchback) continue;
        ++spines;
        const auto shell = interiorShell(p);
        const auto origin = grid::cellOrigin(shell.collision.cell);
        const auto c = p.stairs->centre();
        for (const auto& floor : p.floors) {
            if (floor.base == 0) continue;
            const auto point = p.world({c.x, floor.base - .08f, c.y});
            const glm::vec3 local(point - glm::dvec3(origin.x, 0, origin.y));
            CHECK(std::any_of(shell.collision.boxes.begin(), shell.collision.boxes.end(), [&](const auto& box) {
                return box.half.y > 1.f && glm::all(glm::lessThan(glm::abs(local - box.centre), box.half));
            }));
        }
    }
    CHECK(spines > 0);
}

TEST_CASE("shared and open office floors have a walkable route from the lift and return stairs") {
    using namespace gen;
    int shared = 0, direct = 0;
    for (int seed = 0; seed < 80 && (shared < 4 || direct < 4); ++seed) {
        Placement tower;
        tower.type = BuildingType::HighRise;
        tower.seed = seed;
        tower.lot = {{-19, -20}, {19, 20}};
        const auto p = *interiorPlan(tower, {0, 0});
        if (!p.switchback || p.atrium || !p.shaft) continue;
        const bool suites = sharedOffice(p, 1);
        if ((suites ? shared : direct) >= 4) continue;
        const auto core = officeCore(p, 1);
        const auto b = p.floors[1].bounds.inset(.31f);
        const float side = core.centre().x < b.centre().x ? 1.f : -1.f;
        const float edge = side > 0 ? core.max.x : core.min.x;
        if (std::abs((side > 0 ? b.max.x : b.min.x) - edge) < 6.1f) continue;
        INFO("seed " << seed << " shared " << suites << " side " << side);
        const auto layout = interiorLayout(p, 1);
        CHECK(layout.rooms.front().use == (suites ? RoomUse::Hall : RoomUse::Work));
        const auto shell = interiorShell(p, 1);
        phys::World world;
        const auto ids = world.addStatic(shell.collision);
        const auto lift = p.liftAt(1);
        const auto& t = *p.stairs;
        const float aisle = edge + side * .99f;
        const auto walk = [&](glm::vec3 start) {
            phys::Player player(world, p.world(start));
            const auto go = [&](glm::vec2 target) {
                for (int frame = 0; frame < 1100; ++frame) {
                    const auto at = p.local(player.position());
                    const glm::vec2 delta = target - glm::vec2(at.x, at.z);
                    if (glm::length(delta) < .1f) return true;
                    player.step({.move = glm::normalize(delta), .walk = true}, phys::World::kStep);
                    world.step();
                }
                return false;
            };
            REQUIRE(go({aisle, start.z}));
            const float entry = suites ? b.min.y + 1.48f : b.max.y - 1.5f;
            REQUIRE(go({aisle, entry}));
            REQUIRE(go({edge + side * (suites ? 2.71f : 1.79f), entry}));
            CHECK(p.local(player.position()).y == doctest::Approx(p.floors[1].base).epsilon(.02));
        };
        walk(lift);
        walk({t.centre().x + .74f, lift.y, t.min.y - .83f});
        world.remove(ids);
        ++(suites ? shared : direct);
    }
    CHECK(shared == 4);
    CHECK(direct == 4);
}

TEST_CASE("compact towers keep usable workstations above reception") {
    using namespace gen;
    for (int seed = 0; seed < 72; ++seed) {
        Placement tower;
        tower.type = BuildingType::HighRise;
        tower.seed = seed;
        tower.lot = {{-7.55f, -7.55f}, {7.55f, 7.55f}};
        const auto p = *interiorPlan(tower, {0, 0});
        for (int index : {1, int(p.floors.size()) - 1}) {
            const auto layout = interiorLayout(p, index);
            const auto core = officeCore(p, index);
            const auto b = p.floors[index].bounds;
            INFO("seed " << seed << " floor " << index << " available sides "
                 << core.min.x - b.min.x << " " << b.max.x - core.max.x);
            CHECK(std::any_of(layout.parts.begin(), layout.parts.end(), [&](const InteriorPart& part) {
                return part.solid && part.hi.x - part.lo.x > 1.5f &&
                       std::abs(part.hi.y - p.floors[index].base - .79f) < .001f;
            }));
        }
    }
}
