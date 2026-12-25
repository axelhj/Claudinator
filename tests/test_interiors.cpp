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

}              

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
            if (i + 1 == int(plan.floors.size()) && !plan.roofParapet) CHECK(flight.empty());
            else {
                REQUIRE_FALSE(flight.empty());
                CHECK(flight.back().hi.y == doctest::Approx(floor.top));
                for (std::size_t k = 1; k < flight.size(); ++k)
                    CHECK(flight[k].hi.y - flight[k - 1].hi.y <= phys::Player::kStepUp);
            }
        }
    }
}

TEST_CASE("bedroom partitions meet the interior face of both outside walls") {
    auto plan = sample(gen::BuildingType::Victorian, 42);
    plan.stairs.reset();                                                                            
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

TEST_CASE("a roof stair opens onto the deck and a player can return") {
    auto p = sample(gen::BuildingType::Office,0);
    for (int seed = 1; seed < 80 && !p.roofParapet; ++seed) p = sample(gen::BuildingType::Office,seed);
    REQUIRE(p.roofParapet > 0);
    REQUIRE(p.stairs);
    const auto& stair = *p.stairs;
    const auto& floor = p.floors.back();
    const float x = stair.centre().x;
    const auto shell = gen::interiorShell(p,int(p.floors.size())-1);
    phys::World world;
    const auto bodies = world.addStatic(shell.collision);
    phys::Player player(world,p.world({x,floor.base+.02f,stair.min.y-.52f}));
    for (float direction : {1.f,-1.f}) {
        for (int i = 0; i < 700; ++i) {
            player.step({.move = {0,direction},.walk = true},phys::World::kStep);
            world.step();
            if (direction > 0 ? player.feet().z > stair.max.y+.8f : player.feet().z < stair.min.y-.38f) break;
        }
        CHECK(player.feet().y == doctest::Approx(direction > 0 ? floor.top : floor.base).epsilon(.01));
    }
    world.remove(bodies);
}

TEST_CASE("a shot opens only the hit window and a player can jump through") {
    auto p = sample(gen::BuildingType::Office,0);
    for (int seed = 1; seed < 100 && p.floors.front().facade.a.kind != gen::WindowKind::CurtainWall; ++seed)
        p = sample(gen::BuildingType::Office,seed);
    const auto& f = p.floors[1];
    REQUIRE(f.facade.a.kind == gen::WindowKind::CurtainWall);
    const auto bays = repeatAlong(f.bounds.size().x,f.facade.bay);
    const float x = f.bounds.min.x+bays.centre(bays.count/2);
    const glm::vec3 from(x,f.base+1.5f,f.bounds.max.y-.8f);
    phys::World world;
    auto bodies = world.addStatic(gen::interiorShell(p,1).collision);
    JPH::BodyID id;
    glm::vec3 hit;
    REQUIRE(world.castRay(from,{0,0,1},2.f,id,hit));
    CHECK_FALSE(p.breakWindow(hit-glm::vec3(0,1.4f,0)));
    REQUIRE(p.breakWindow(hit));
    CHECK_FALSE(p.breakWindow(hit));
    world.remove(bodies);
    bodies = world.addStatic(gen::interiorShell(p,1).collision);
    CHECK_FALSE(world.castRay(from,{0,0,1},2.f,id,hit));
    CHECK(world.castRay(from+glm::vec3(bays.step,0,0),{0,0,1},2.f,id,hit));
    phys::Player player(world,p.world({x,f.base+.02f,f.bounds.max.y-2.1f}));
    for (int i = 0; i < 120; ++i) {
        player.step({.move = {0,1},.jump = i == 12},phys::World::kStep);
        world.step();
    }
    CHECK(player.feet().z > f.bounds.max.y+.4f);
    world.remove(bodies);
}

TEST_CASE("house layouts vary while reserving stairs and one cooking area") {
    int least = 10000, most = 0;
    for (int seed = 0; seed < 40; ++seed) {
        const auto p = sample(gen::BuildingType::Villa,seed);
        const auto layout = gen::interiorLayout(p,0);
        int kitchens = 0, living = 0;
        for (const auto& room : layout.rooms) {
            kitchens += room.use == gen::RoomUse::Kitchen;
            living += room.use == gen::RoomUse::Living;
        }
        CHECK(kitchens == 1);
        CHECK(living == 1);
        int walls = 0;
        for (const auto& part : layout.parts) {
            walls += part.hi.y-part.lo.y > 2.1f;
            if (p.stairs) CHECK((part.lo.x >= p.stairs->max.x || part.hi.x <= p.stairs->min.x ||
                                part.lo.z >= p.stairs->max.y || part.hi.z <= p.stairs->min.y));
        }
        least = std::min(least,walls);
        most = std::max(most,walls);
    }
    CHECK(most > least);
}

TEST_CASE("exterior trim and terraces leave the interior stairwell open") {
    for (const auto type : {gen::BuildingType::Office, gen::BuildingType::Loft, gen::BuildingType::HighRise}) {
        for (int seed = 0; seed < 12; ++seed) {
            CAPTURE(seed);
            const auto p = sample(type, seed);
            REQUIRE(p.stairs);
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            gen::generateBuilding(m, type, seed, {{-25, -24}, {25, 24}}, 0, 0);
            const auto centre = p.stairs->centre();
            const auto cross = [](glm::vec2 a, glm::vec2 b) { return a.x * b.y - a.y * b.x; };
            for (std::size_t i = 0; i < vertices.size(); i += 3) {
                const auto& v = vertices[i];
                if (std::abs(v.normal.y) < .99f || v.pos.y < 2.5f ||
                    v.pos.y >= p.floors.back().top + (p.roofParapet > 0 ? .02f : -.6f)) continue;
                const auto at = [&](int j) {
                    const auto q = vertices[i+j].pos;
                    return glm::vec2(q.x, q.z) - centre;
                };
                const auto a = at(0), b = at(1), c = at(2);
                const float ab = cross(a,b), bc = cross(b,c), ca = cross(c,a);
                REQUIRE((std::min({ab,bc,ca}) < 0.f && std::max({ab,bc,ca}) > 0.f));
            }
        }
    }
}

TEST_CASE("each occupied building family has jumpable broken windows") {
    using T = gen::BuildingType;
    for (auto type : {T::Office,T::Villa,T::Victorian,T::Loft,T::HighRise}) {
        for (int seed = 0; seed < 10; ++seed) {
            CAPTURE(int(type)); CAPTURE(seed);
            auto plan = sample(type,seed);
            const int i = int(plan.floors.size())-1;
            const auto& f = plan.floors.back();
            const auto wall = footprintWalls(f.bounds.min,f.bounds.max,f.base)[2];
            const float edge = std::min(f.facade.corner,wall.width*.25f);
            const auto bays = repeatAlong(wall.width-2.f*edge,f.facade.bay);
            REQUIRE(plan.breakWindow(plan.world(wall.frame.at(edge+bays.centre(0),1.4f,-.1f))));
            const auto r = plan.broken.back().opening;
            CHECK(r.w() > .85f);
            CHECK(r.h() > phys::Player::kHeight+.12f);
            CHECK(r.min.y <= .4f);
            CHECK(i == plan.broken.back().floor);
        }
    }
}
