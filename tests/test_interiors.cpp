#include "gen/interior.hpp"
#include "physics.hpp"
#include "player.hpp"

#include <doctest.h>

namespace {

gen::InteriorPlan sample(gen::BuildingType type, std::uint64_t seed) {
    gen::Placement building;
    building.type = type;
    building.seed = seed;
    building.lot = {{-25, -24}, {25, 24}};
    return *gen::interiorPlan(building, {0, 0});
}

}  // namespace

TEST_CASE("interior floor finishes cover only the walking surface with continuous UVs") {
    const auto check = [](const gen::InteriorPlan& plan) {
        const auto shell = gen::interiorShell(plan);
        std::optional<Material> finish;
        for (const Vertex& v : shell.mesh) {
            const auto material = Material(v.material);
            if (material != Material::FloorBoards && material != Material::FloorTile && material != Material::Concrete)
                continue;
            if (!finish) finish = material;
            CHECK(material == *finish);
            CHECK(v.normal.y > 0.999f);
            CHECK(v.uv == glm::vec2(v.pos.x, -v.pos.z));
        }
        REQUIRE(finish);
        return *finish;
    };
    CHECK(check(sample(gen::BuildingType::Victorian, 42)) == Material::FloorBoards);
    bool concrete = false, tile = false, timber = false;
    for (std::uint64_t seed = 0; seed < 24 && !(concrete && tile && timber); ++seed) {
        const Material material = check(sample(gen::BuildingType::Office, seed));
        concrete |= material == Material::Concrete;
        tile |= material == Material::FloorTile;
        timber |= material == Material::FloorBoards;
    }
    CHECK((concrete && tile && timber));
}

TEST_CASE("room layouts stay inside the floor and stairs reach its next storey") {
    for (const auto type : {gen::BuildingType::Victorian, gen::BuildingType::Villa, gen::BuildingType::Loft,
                            gen::BuildingType::Office, gen::BuildingType::HighRise}) {
        const auto plan = sample(type, 42);
        for (int i = 0; i < int(plan.floors.size()); ++i) {
            const auto floor = plan.floors[std::size_t(i)];
            const auto layout = gen::interiorLayout(plan, i);
            REQUIRE_FALSE(layout.rooms.empty());
            for (const auto& room : layout.rooms) {
                CHECK(glm::all(glm::greaterThan(room.bounds.min, floor.bounds.min)));
                CHECK(glm::all(glm::lessThan(room.bounds.max, floor.bounds.max)));
            }
            const auto flight = gen::interiorStairs(plan, i);
            if (i + 1 == int(plan.floors.size())) CHECK(flight.empty());
            else {
                REQUIRE_FALSE(flight.empty());
                CHECK(flight.back().hi.y == doctest::Approx(plan.floors[std::size_t(i + 1)].base));
                for (std::size_t k = 1; k < flight.size(); ++k)
                    CHECK(flight[k].hi.y - flight[k - 1].hi.y <= phys::Player::kStepUp);
            }
        }
    }
}

TEST_CASE("bedroom partitions meet the interior face of both outside walls") {
    auto plan = sample(gen::BuildingType::Victorian, 42);
    plan.stairs.reset();  // expose the partition along the side normally reserved for the stairwell
    REQUIRE(plan.floors.size() > 1);
    const auto& floor = plan.floors[1];
    const auto shell = floor.bounds.inset(gen::kInteriorWallDepth);
    const auto layout = gen::interiorLayout(plan, 1);
    bool left = false, right = false;
    for (const auto& part : layout.parts) {
        if (!part.solid || part.hi.y - part.lo.y < 2.0f) continue;
        left |= part.lo.x == shell.min.x;
        right |= part.hi.x == shell.max.x;
    }
    CHECK(left);
    CHECK(right);
}

TEST_CASE("a player climbs the stairs into the next storey") {
    const auto plan = sample(gen::BuildingType::Office, 42);
    REQUIRE(plan.stairs);
    const auto floor = plan.floors[1].base;
    const auto& stair = *plan.stairs;
    const float x = stair.centre().x;
    const auto shell = gen::interiorShell(plan);
    phys::World world;
    const auto bodies = world.addStatic(shell.collision);
    phys::Player player(world, glm::vec3(plan.world({x, plan.door.y + .02f, stair.min.y - .52f})));
    const phys::PlayerInput walk{.move = {0, 1}, .walk = true};
    float highest = 0.0f;
    for (int i = 0; i < 385; ++i) {
        player.step(walk, phys::World::kStep);
        world.step();
        highest = std::max(highest, player.feet().y);
    }
    CHECK(highest >= floor - .04f);
    CHECK(player.feet().z > stair.max.y);
    world.remove(bodies);
}

TEST_CASE("selected towers have two or three storey atriums with a real floor void") {
    int doubleHeight = 0, tripleHeight = 0;
    for (std::uint64_t seed = 0; seed < 100; ++seed) {
        const auto plan = sample(gen::BuildingType::HighRise, seed);
        if (!plan.atrium) continue;
        if (plan.atriumStoreys == 2) ++doubleHeight;
        if (plan.atriumStoreys == 3) ++tripleHeight;
        if (doubleHeight + tripleHeight != 1) continue;
        const auto centre = plan.atrium->centre();
        const auto shell = gen::interiorShell(plan);
        phys::World world;
        const auto bodies = world.addStatic(shell.collision);
        world.step();
        const float y = world.groundBelow(centre.x, centre.y, plan.floors[1].base + .3f, -1.0f);
        CHECK(y == doctest::Approx(plan.door.y));
        world.remove(bodies);
    }
    CHECK(doubleHeight > 0);
    CHECK(tripleHeight > 0);
}
