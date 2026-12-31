#include "gen/interior.hpp"
#include "gen/airfield.hpp"
#include "facility_details.hpp"
#include "tower_crowns.hpp"
#include "gen/office_floor.hpp"
#include "gen/office_roof.hpp"
#include "gen/cell.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include <doctest.h>
#include <chrono>
#include <thread>
#include <utility>

using gen::BuildingType;

static gen::InteriorPlan requireInterior(const gen::Placement& plot) {
    INFO("type " << int(plot.type) << " seed " << plot.seed);
    auto plan = gen::interiorPlan(plot, {0, 0});
    REQUIRE(plan);
    return std::move(*plan);
}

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
        const auto p = requireInterior(tower);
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
        const auto p = requireInterior(tower);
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
        const auto p = requireInterior(tower);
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

TEST_CASE("return stairs lead through flat roof exits and back down") {
    using namespace gen;
    for (auto type : {BuildingType::HighRise, BuildingType::Warehouse, BuildingType::Flex}) {
        int tested = 0;
        for (int seed = 0; seed < 80 && tested < 4; ++seed) {
            Placement plot;
            plot.type = type;
            plot.seed = seed;
            plot.lot = {{-20, -21}, {20, 21}};
            auto p = requireInterior(plot);
            if (!p.roofParapet || !p.switchback) continue;
            const auto& floor = p.floors.back();
            const auto shell = interiorShell(p, int(p.floors.size()) - 1);
            phys::World world;
            const auto ids = world.addStatic(shell.collision);
            const auto traverse = [&](Footprint s, float base, float top) {
                INFO("type " << int(type) << " seed " << seed << " height " << top - base << " run " << s.size().y);
                const float left = s.min.x + s.size().x * .25f, right = s.max.x - s.size().x * .25f;
                const float turn = s.max.y - .59f, landing = s.min.y - .71f;
                phys::Player player(world, p.world({left, base + .025f, landing}));
                const auto walk = [&](float x, float z) {
                    for (int frame = 0; frame < 1100; ++frame) {
                        const auto at = p.local(player.position());
                        const auto delta = glm::vec2(x - at.x, z - at.z);
                        if (glm::length(delta) < .11f) return true;
                        player.step({.move = glm::normalize(delta), .walk = true}, phys::World::kStep);
                        world.step();
                    }
                    const auto at = p.local(player.position());
                    MESSAGE("Stopped at " << at.x << ", " << at.y << ", " << at.z);
                    return false;
                };
                REQUIRE(walk(left, turn));
                REQUIRE(walk(right, turn));
                REQUIRE(walk(right, landing));
                CHECK(std::abs(player.feet().y - top) < .08f);
                REQUIRE(walk(right, turn));
                REQUIRE(walk(left, turn));
                REQUIRE(walk(left, landing));
                CHECK(std::abs(player.feet().y - base) < .08f);
            };
            traverse(*p.stairs, floor.base, floor.top);
            if (type == BuildingType::Warehouse && p.hall->officeFace >= 0)
                traverse(hallStairs(p.hall->bounds), 0, p.hall->height);
            if (type == BuildingType::HighRise)
                traverse(*p.stairs, p.door.y, p.floors.front().top);
            ++tested;
            world.remove(ids);
        }
        CHECK(tested == 4);
    }
}

TEST_CASE("fuel kiosk maintenance stair connects the apron and roof") {
    gen::Placement station;
    station.fuel = true;
    station.footprint = {{-10, -22}, {10, 0}};
    gen::CellColliders scene{};
    scene.boxes = gen::buildingBoxes(station);
    phys::World world;
    const auto ids = world.addStatic(scene);
    phys::Player player(world, {7.72f, .02f, -14.f});
    for (int i = 0; i < 145; ++i) {
        player.step({.move = {0, -1}, .walk = true}, phys::World::kStep);
        world.step();
    }
    for (int i = 0; i < 440; ++i) {
        player.step({.move = {-1, 0}, .walk = true}, phys::World::kStep);
        world.step();
    }
    CHECK(player.feet().x < -1.f);
    CHECK(player.feet().y == doctest::Approx(4.13f).epsilon(.01));
    world.remove(ids);
}

TEST_CASE("tower floor heights and deck openings match the exterior including setbacks") {
    using namespace gen;
    int landmarks = 0, modest = 0, shop = 0;
    for (int seed = 0; seed < 96; ++seed) {
        Placement plot;
        plot.type = BuildingType::HighRise;
        plot.seed = seed;
        const float span = seed % 2 ? 19.f : 8.5f;
        plot.lot = {{-span, -span}, {span, span}};
        const auto p = requireInterior(plot);
        const auto tower = randomBuilding(plot.type, seed, plot.lot, 0).highRise;
        const auto sections = highRiseSections(tower);
        CHECK((p.roofParapet > 0) == (tower.crown != Crown::Pyramid));
        CHECK(std::abs(p.floors.back().top - sections.back().base - facadeHeight(sections.back().facade)) < .002f);
        bool returning = false;
        const auto entry = towerStair(tower, sections, returning);
        REQUIRE(p.stairs);
        CHECK(returning == p.switchback);
        CHECK(entry.min == p.stairs->min);
        CHECK(entry.max == p.stairs->max);
        if (p.roofParapet) {
            const auto plant = towerPlant(p.floors.back().bounds, entry, p.floors.back().top, p.crown);
            CHECK((plant.min.x > entry.max.x + .9f || plant.max.x < entry.min.x - .9f));
        }
        const auto lobby = interiorLayout(p, 0);
        if (seed % 2) {
            CHECK(tower.tower.floorHeight >= 4.1f);
            CHECK(p.floors.front().top >= 7.f);
            CHECK_FALSE(lobby.trees.empty());
            CHECK(lobby.reception.z > 0.f);
            landmarks += p.floors.front().top >= 8.f;
        } else {
            CHECK(lobby.trees.empty());
            ++modest;
        }
        for (auto type : {BuildingType::Office, BuildingType::Loft}) {
            plot.type = type;
            const auto office = requireInterior(plot);
            CHECK(office.roofParapet > 0);
            REQUIRE(office.stairs);
            CHECK_FALSE(interiorStairs(office, int(office.floors.size()) - 1).empty());
            shop += office.use == InteriorUse::Shop;
        }
    }
    CHECK(landmarks > 0);
    CHECK(modest > 0);
    CHECK(shop > 0);
}

TEST_CASE("facilities keep entrance and helipad clear across changes in detail") {
    checkFacilityDetails();
}

TEST_CASE("facilities retain their sites and have occupiable rooms and stairs" * doctest::test_suite("full")) {
    using namespace gen;
    const auto& plan = plan42();
    int walked = 0;
    const auto inspect = [&](glm::dvec2 at, glm::dvec2 forward, Facility facility, double base, int category) {
        INFO("Site " << at.x << ", " << at.y << " group " << category);
        const auto cell = grid::cellAt(at.x,at.y);
        const auto origin = grid::cellOrigin(cell);
        const auto buildings = planCell(plan,cell);
        const auto hit = [&](const Placement& b) {
            return b.facility == facility && glm::distance(at,origin+glm::dvec2(b.centre))<.001;
        };
        REQUIRE(std::count_if(buildings.begin(),buildings.end(),hit)==1);
        const auto& b = *std::find_if(buildings.begin(),buildings.end(),hit);
        CHECK(glm::dot(b.forward,glm::vec2(forward))>.9999f);
        if (base>0.) CHECK(std::abs(b.base-base)<.001f);
        else CHECK(b.walk.width>0);
        const auto collision = buildingBoxes(b);
        REQUIRE(!collision.empty());
        const auto p = interiorPlan(b,origin);
        REQUIRE(p);
        REQUIRE(p->stairs);
        REQUIRE(p->floors.size()==2);
        CHECK(std::abs(p->door.x)<.001f);
        const bool studio = facility==Facility::Newsroom;
        if (studio) {
            CHECK(p->floors.back().top==doctest::Approx(town::Station::kHeight));
            CHECK(collision.front().centre.y+collision.front().half.y==doctest::Approx(b.base+town::Station::kHeight));
        }
        const auto upper = interiorLayout(*p,1);
        REQUIRE(!upper.rooms.empty());
        CHECK(upper.rooms.front().use==(studio ? RoomUse::Dispatch : RoomUse::Bedroom));
        CHECK(upper.parts.size()>60);
        if (walked & category) return;
        walked |= category;
        auto shell = interiorShell(*p);
        const auto entry = p->world(p->door+glm::vec3(0,-.1f,1.f));
        shell.collision.boxes.push_back({{float(entry.x-origin.x),float(entry.y),float(entry.z-origin.y)},
                                         {1.f,.10f,1.14f},p->front});
        phys::World world;
        world.addStatic(shell.collision);
        phys::Player player(world,p->world(p->door+glm::vec3(0,.1f,1.f)));
        const auto walk = [&](glm::vec2 dir,float z) {
            for (int i=0;i<900;++i) {
                player.step({.move=dir,.walk=true},phys::World::kStep);
                world.step();
                if ((p->local(player.position()).z-z)*glm::dot(dir,p->front)>0) return true;
            }
            return false;
        };
        REQUIRE(walk(-p->front,p->door.z-1.42f));
        player.teleport(p->world({p->stairs->centre().x,p->door.y+.04f,p->stairs->min.y-.58f}));
        REQUIRE(walk(p->front,p->stairs->max.y+.36f));
        CHECK(std::abs(p->local(player.position()).y-p->floors[1].base)<.13f);
    };
    for (const auto& s : plan.studios()) inspect(s.centre,s.front,Facility::Newsroom,s.base,1);
    for (const auto& a : plan.airfields()) if (a.military)
        for (auto v : barracksOf(a)) inspect(a.at(v.x,v.y),-a.side,Facility::Barracks,a.height+kApronLift,2);
    MESSAGE(plan.outposts().size()," remote barracks, ",plan.studios().size()," newsrooms");
    REQUIRE(plan.outposts().size()>=4);
    for (const auto& cabin : plan.outposts()) {
        CHECK_FALSE(plan.onAirfield(cabin.centre,1500.));
        CHECK_FALSE(plan.waterReserved(cabin.centre,11.));
        if (!(walked&4)) MESSAGE("Remote barracks at ",cabin.centre.x,", ",cabin.centre.y," facing ",cabin.front.x,", ",cabin.front.y);
        inspect(cabin.centre,cabin.front,Facility::Barracks,0.,4);
    }
    CHECK(walked==7);
}
