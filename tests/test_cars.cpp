#include "gen/car_study.hpp"
#include "gen/car.hpp"
#include "gen/cell.hpp"
#include "gen/parking.hpp"
#include "gen/colliders.hpp"
#include "gen/road_mesh.hpp"
#include "gen/signs.hpp"
#include "gen/vegetation.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include "cars.hpp"
#include "play.hpp"

#include <chrono>
#include <thread>

#include <algorithm>
#include <cmath>

using gen::Model;

TEST_CASE("new cars enter traffic with distinct sizes and powertrains") {
    Rng r(42);
    std::array<int, gen::kModelCount> seen{};
    for (int i = 0; i < 500; ++i) ++seen[int(gen::pickModel(r, false))];
    for (Model m : {Model::Hatchback, Model::Estate, Model::Executive, Model::Pickup}) {
        CHECK(seen[int(m)] > 0);
        CHECK(gen::carSpec(m).model == m);
    }
    const auto compact = gen::carSpec(Model::Hatchback), wagon = gen::carSpec(Model::Estate);
    const auto pickup = gen::carSpec(Model::Pickup), saloon = gen::carSpec(Model::Executive);
    CHECK(compact.length < wagon.length);
    CHECK(compact.mass < wagon.mass);
    CHECK(wagon.mass < pickup.mass);
    CHECK(compact.torqueNm < wagon.torqueNm);
    CHECK(wagon.torqueNm < saloon.torqueNm);
    CHECK(pickup.dragArea > saloon.dragArea);
    CHECK(pickup.maxRpm < compact.maxRpm);
}

TEST_CASE("vans allow a seated driver to sit upright ahead of the backrest") {
    for (Model m : {Model::Van, Model::BoxVan}) {
        CAPTURE(int(m));
        CHECK(gen::carCabin(m).headroom >= 0.95f);
    }
}

TEST_CASE("car meshes: valid, on the ground, the size of their box") {
    for (Model m : {Model::Sedan, Model::Coupe, Model::Suv, Model::Hatchback, Model::HatchUpright, Model::CoupeShort, Model::Estate,
                    Model::Executive, Model::Pickup, Model::Van, Model::BoxVan, Model::Taxi, Model::Saetta, Model::SaettaSport, Model::Roadster}) {
        CAPTURE(int(m));
        const glm::vec3 h = gen::carHalfExtents(m);
        for (int lod = 0; lod < 2; ++lod) {                  
            const std::vector<Vertex> v = gen::carMesh(m, lod);
            mesh_checks::checkValid(v, 0.3f);
            for (float end : {-1.f,1.f})
                for (float side : {-1.f,1.f})
                    CHECK(std::any_of(v.begin(),v.end(),[&](const Vertex& x) {
                        return x.material == std::uint32_t(Material::Lamp) &&
                               end*x.pos.z > h.z-.2f && side*x.pos.x > .34f;
                    }));
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const Vertex& x : v) lo = glm::min(lo, x.pos), hi = glm::max(hi, x.pos);
            CHECK(lo.y == doctest::Approx(0.0f).epsilon(0.01));
            CHECK(hi.y == doctest::Approx(2.0f * h.y).epsilon(0.02));
            CHECK(hi.z - lo.z == doctest::Approx(2.0f * h.z).epsilon(0.05));
            CHECK(hi.x - lo.x == doctest::Approx(2.0f * h.x).epsilon(0.05));
        }
        CHECK(gen::carMesh(m, 1).size() < gen::carMesh(m, 0).size() / 2);
    }
}

TEST_CASE("car interiors: near by behind see-through glass, inside the body; the eye in the cabin") {
    for (Model m : {Model::Sedan, Model::Coupe, Model::Suv, Model::Hatchback, Model::HatchUpright, Model::CoupeShort, Model::Estate,
                    Model::Executive, Model::Pickup, Model::Van, Model::BoxVan, Model::Taxi, Model::Saetta}) {
        CAPTURE(int(m));
        const auto count = [](const std::vector<Vertex>& v, Material mat) {
            return std::count_if(v.begin(), v.end(), [&](const Vertex& x) { return x.material == std::uint32_t(mat); });
        };
        const std::vector<Vertex> near = gen::carMesh(m, 0), far = gen::carMesh(m, 1);
        CHECK(count(near, Material::CarGlass) > 0);
        const auto driverEye = gen::carEye(m);
        int front = 0, seals = 0;
        for (const auto& pane : near) {
            if (pane.material != std::uint32_t(Material::CarGlass) || pane.windowId != 1u) continue;
            ++front;
            CHECK(pane.pos.z > driverEye.z);
            if (std::any_of(near.begin(),near.end(),[&](const auto& v){
                return v.material == std::uint32_t(Material::Rubber) && v.pos == pane.pos;
            })) ++seals;
        }
        CHECK(front > 0);
        CHECK(seals >= 4);
        CHECK(count(near, Material::Glass) < count(near, Material::CarGlass));                     
        CHECK(count(far, Material::CarGlass) == 0);
        CHECK(count(near, Material::Cloth) > 300);                          
        CHECK(count(gen::carParts(m, false).body, Material::Cloth) == 0);
                                                                                               
        const gen::CarParts parts = gen::carParts(m, true);
        for (int side = 0; side < 2; ++side) {
            CHECK(parts.doors[side].size() > 100);
            for (const Vertex& x : parts.doors[side]) CHECK((x.pos.x > 0.0f) == (side == 0));
        }
        CHECK(count(parts.doors[0], Material::CarGlass) > 0);               
        CHECK(!parts.steering.empty());
        const std::size_t whole = parts.body.size() + parts.doors[0].size() + parts.doors[1].size() + parts.steering.size();
        CHECK(whole == near.size() - 4 * gen::carWheel(m).size());
                                                                                             
                                      
        const glm::vec3 h = gen::carHalfExtents(m);
        for (const Vertex& x : near)
            if (x.material == std::uint32_t(Material::Cloth)) {
                CHECK(std::abs(x.pos.x) < h.x + 0.01f);
                CHECK(std::abs(x.pos.z) < h.z - 0.1f);
                CHECK(x.pos.y > 0.25f);
            }
        const glm::vec3 eye = gen::carEye(m);
        CHECK(eye.x > 0.2f);                                     
        CHECK(eye.y > 1.0f);
        CHECK(eye.y < 2.0f * h.y - 0.15f);
        CHECK(std::abs(eye.z) < h.z * 0.6f);
    }
}

TEST_CASE("parked cars: deterministic, owned by their cell, on the road or by a building") {
    const town::Plan& plan = plan42();
    int kerbside = 0, total = 0;
    for (const grid::CellCoord cell : {grid::CellCoord{-1, -1}, {0, -1}, {-7, -4}, {-7, -3}, {8, 7}, {1, 0}, {-2, 1}, {0, -2}, {-4, 0}, {2, -1}, {-2, -2}}) {
        CAPTURE(cell.x);
        CAPTURE(cell.z);
        const std::vector<gen::Placement> b = gen::planCell(plan, cell);
        const std::vector<gen::Plant> cars = gen::parkCars(plan, cell, b);
        const std::vector<gen::Plant> again = gen::parkCars(plan, cell, b);
        REQUIRE(cars.size() == again.size());
        const glm::dvec2 o = grid::cellOrigin(cell);
        for (std::size_t i = 0; i < cars.size(); ++i) {
            const gen::Plant& c = cars[i];
            CHECK(c.pos == again[i].pos);
            CHECK(gen::isCar(c.model));
            const glm::dvec2 w = o + glm::dvec2(c.pos.x, c.pos.z);
            const float road = float(gen::roadHeight(plan.island(), w));
            if (std::abs(c.pos.y - road) < .15f) ++kerbside;
            CHECK(c.pitch == again[i].pitch);
            if (c.model == Model::Taxi) {                               
                CHECK(c.tint == gen::kTaxiPaint);
                CHECK(plan.zoneAt(w) == grid::Zone::Downtown);
            }
            CHECK(c.pos.x > -20.0f);                                                                 
            CHECK(c.pos.x < float(grid::kCellSize) + 20.0f);
                                             
            for (std::size_t j = 0; j < i; ++j)
                if (std::abs(c.pos.y - cars[j].pos.y) < 1.8f)
                    CHECK(glm::length(glm::vec2(c.pos.x - cars[j].pos.x, c.pos.z - cars[j].pos.z)) > 2.5f);
        }
        total += int(cars.size());
    }
    MESSAGE("parked cars: ", total, ", at the kerb: ", kerbside);

    CHECK(total > 20);
    CHECK(kerbside > 10);
}


TEST_CASE("parked cars: none where a tree stands, drawn and in the colliders alike") {
    std::vector<gen::Plant> one = {{Model::Sedan, {0.0f, 0.0f, 0.0f}, 0.0f, 1.0f, glm::vec3(1.0f)},
                                   {Model::Sedan, {10.0f, 0.0f, 0.0f}, 0.0f, 1.0f, glm::vec3(1.0f)}};
    const std::vector<gen::Plant> trees = {{Model::BroadleafA, {0.5f, 0.0f, 1.5f}, 0.0f, 1.0f, glm::vec3(1.0f)},
                                           {Model::BroadleafA, {13.5f, 0.0f, 0.0f}, 0.0f, 1.0f, glm::vec3(1.0f)}};
    gen::dropCarsInTrees(one, trees);
    REQUIRE(one.size() == 1);
    CHECK(one[0].pos.x == 10.0f);

    const town::Plan& plan = plan42();
    for (const grid::CellCoord cell : {grid::CellCoord{-7, -4}, {8, 7}}) {
        const gen::Instances plants = gen::plantCell(plan, cell, 0);
        std::vector<gen::Plant> drawn, standing;
        for (const gen::InstanceGroup& g : plants.groups)
            for (std::uint32_t i = g.first; i < g.first + g.count; ++i) {
                const gen::Instance& in = plants.data[i];
                (gen::isCar(g.model) ? drawn : standing).push_back({g.model, in.pos, in.yaw, in.scale, in.tint});
            }
        std::vector<gen::Plant> kept = drawn;
        gen::dropCarsInTrees(kept, standing);
        CHECK(kept.size() == drawn.size());
        CHECK(gen::cellColliders(plan, cell).cars.size() == drawn.size());
    }
}

TEST_CASE("traffic signs: deterministic, by the road facing along it, text and symbols, a valid mesh") {
    const town::Plan& plan = plan42();
    int text = 0, symbol = 0;
    for (const grid::CellCoord cell : {grid::CellCoord{-1, -1}, {0, -1}, {-1, 0}, {0, 0}, {-7, -4}, {8, 7}}) {
        const std::vector<gen::SignSpot> s = gen::signSpots(plan, cell), again = gen::signSpots(plan, cell);
        REQUIRE(s.size() == again.size());
        for (std::size_t i = 0; i < s.size(); ++i) {
            CHECK(s[i].pos == again[i].pos);
            CHECK(grid::cellAt(s[i].pos.x, s[i].pos.y) == cell);
            CHECK(glm::length(s[i].face) == doctest::Approx(1.0));
            CHECK(std::abs(s[i].base - s[i].ground) < 4.0);
            (s[i].kind == gen::kTextSign ? text : symbol) += 1;
        }
        if (cell == grid::CellCoord{-1, -1} && !s.empty())
            MESSAGE("a sign at " << s[0].pos.x << ", " << s[0].base << ", " << s[0].pos.y << " facing " << s[0].face.x << ", " << s[0].face.y);
        std::vector<Vertex> v;
        MeshBuilder m(v);
        gen::addSigns(m, plan, cell, 0);
        if (!v.empty()) mesh_checks::checkValid(v);
    }
    MESSAGE(text << " text signs, " << symbol << " symbol signs");
    CHECK(text > 3);
    CHECK(symbol > 1);
}

TEST_CASE("parking slots on different decks remain independent") {
    phys::World world;
    Cars cars(world);
    gen::CellColliders cell{};
    cell.cars = {
        {gen::Model::Sedan, {12.0f, 0.0f, 10.0f}, 0.0f, 1.0f, glm::vec3(1.0f)},
        {gen::Model::Sedan, {12.0f, 3.35f, 10.0f}, 0.0f, 1.0f, glm::vec3(1.0f)}
    };
    cars.addCell(cell);
    REQUIRE(cars.enter({13.0f, 0.0f, 10.0f}, 0.4f));
    const auto first = cars.drivenId();
    REQUIRE(cars.hidden().size() == 1);
    CHECK(cars.hidden().front().y == 0.0);
    cars.leave();
    cars.dropCell(cell.cell);
    cars.addCell(cell);
    REQUIRE(cars.enter({13.0f, 3.35f, 10.0f}, 0.4f));
    CHECK(cars.drivenId() != first);
    REQUIRE(cars.hidden().size() == 2);
    CHECK(cars.hidden().back().y == doctest::Approx(3.35));
    cars.leave();
    cars.update({900.f,0.f,0.f});
    REQUIRE(cars.hidden().empty());
    REQUIRE(cars.enter({13.f,0.f,10.f},.4f));
    CHECK(cars.drivenId() == first);
}

TEST_CASE("downtown grid streets have visible kerb parking on the wide roads") {
    const auto& plan = plan42();
    int parked = 0;
    for (const grid::CellCoord cell : {grid::CellCoord{0, 0}, {-1, 0}, {0, -1}, {-1, -1}}) {
        const auto origin = grid::cellOrigin(cell);
        const auto roads = plan.roadsNear(cell, 20.0);
        const auto plants = gen::plantCell(plan, cell, 0);
        for (const auto& group : plants.groups) {
            if (!gen::isCar(group.model)) continue;
            for (auto i = group.first; i < group.first + group.count; ++i) {
                const auto p = plants.data[i].pos;
                const auto at = origin + glm::dvec2(p.x, p.z);
                for (const auto& ref : roads.roads) {
                    const auto& road = *ref.road;
                    if (road.width != 14.0 || road.hood != 0) continue;
                    for (std::size_t k = 1; k < road.pts.size(); ++k) {
                        const double offset = town::segmentDistance(at, road.pts[k - 1], road.pts[k]);
                        if (std::abs(offset - (road.width * 0.5 - 1.05)) < 0.02) ++parked;
                    }
                }
            }
        }
    }
    MESSAGE("Wide downtown street parking: ", parked);
    CHECK(parked > 10);
}

TEST_CASE("debug flight streams a city and keeps local traffic and pedestrians across Tab") {
    const auto& plan = plan42();
    People people(plan.seed());
    Play play(plan, &people);
    Camera camera;
    camera.place({0, 250, 30});
    constexpr float dt = 1.0f / 60.0f;
    for (int i = 0; i < 5000 && (play.traffic().count() < 5 || play.pedestrianCount() < 5); ++i) {
        play.debugFlight(camera, dt);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE_FALSE(play.spawned());
    REQUIRE(play.traffic().count() >= 5);
    REQUIRE(play.pedestrianCount() >= 5);
    std::vector<traffic::Traffic::Seat> before;
    play.traffic().seats(1.0f, before);
    std::vector<glm::vec2> walkers;
    for (int i = 0; i < play.pedestrianCount(); ++i)
        walkers.push_back(play.crowd()->walker(i).pos());
    const auto land = [&] {
        play.landFromDebugFlight(camera);
        play.update({}, {}, dt, camera);
        play.populate(camera, 1.77f, dt);
    };
    land();
    REQUIRE(play.spawned());
    for (int i = 0; i < 6; ++i) play.debugFlight(camera, dt);
    land();
    std::vector<traffic::Traffic::Seat> after;
    play.traffic().seats(1.0f, after);
    for (const auto& seat : before)
        CHECK(std::any_of(after.begin(), after.end(), [&](const auto& other) { return other.id == seat.id; }));
    REQUIRE(play.pedestrianCount() >= int(walkers.size()));
    for (int i = 0; i < int(walkers.size()); ++i)
        CHECK(glm::distance(play.crowd()->walker(i).pos(), walkers[std::size_t(i)]) < 2.0f);
}

TEST_CASE("bullets penetrate the damage thresholds once, smoke alone never starts a fire") {
    phys::World world;
    Cars cars(world);
    gen::CellColliders cell;
    cell.cell = {0,0};
    cell.cars = {{Model::Sedan,{10,0,10},0.f,1.f,{1,0,0}}};
    cars.addCell(cell);
    JPH::BodyID body;
    glm::vec3 hit;
    REQUIRE(world.castRay({10,.8f,2},{0,0,1},16,body,hit));
    auto* car = cars.target(body);
    REQUIRE(car);
    REQUIRE(cars.enter({11,0,10}));
    const auto id = cars.drivenId();
    const auto& pistol = weapons::spec(weapons::Id::Pistol);
    const auto& pump = weapons::spec(weapons::Id::Pump);
    CHECK(pump.joules * pump.rays == 3150);
    for (int i=0; i<25; ++i) car->bulletHit(pistol.joules);
    cars.hurt({},30.f);
    CHECK(cars.damage(id)==.5f);
    CHECK(cars.smoking(id)==0.f);
    CHECK(cars.takeBlasts().empty());
    car->bulletHit(7500);
    cars.hurt({},6.9f);
    CHECK(cars.smoking(id)>=Cars::kFireAfter);
    CHECK(cars.takeBlasts().empty());
    SUBCASE("continued fire triggers an immediate blast") {
        car->bulletHit(4999);
        cars.hurt({},0.f);
        CHECK(cars.takeBlasts().empty());
        car->bulletHit(1);
        cars.hurt({},0.f);
    }
    SUBCASE("burning for seven seconds also detonates") { cars.hurt({},.11f); }
    auto blasts=cars.takeBlasts();
    REQUIRE(blasts.size()==1);
    CHECK(blasts.front().driven);
    CHECK_FALSE(cars.driving());
    CHECK(cars.damage(id)==1.f);
    cars.hurt({},30.f);
    CHECK(cars.takeBlasts().empty());
}

TEST_CASE("appearance studies have finite geometry, wheel contact and different silhouettes") {
    const auto check = [](const auto& vertices) {
        REQUIRE(vertices.size()>500);
        CHECK(vertices.size()%3==0);
        float bottom=100.f;
        for (const auto& v : vertices) {
            REQUIRE(std::isfinite(glm::length(v.pos)));
            REQUIRE(std::isfinite(glm::length(v.normal)));
            bottom=std::min(bottom,v.pos.y);
        }
        CHECK(std::abs(bottom)<.02f);
    };
    for (int i=0;i<6;++i) {
        CAPTURE(i);
        const auto v=gen::study::motorcycle(i);
        check(v);
        mesh_checks::checkValid(v,.3f);
    }
    for (int i=0;i<5;++i) for (int j=1;j<=2;++j) {
        CAPTURE(i);
        CAPTURE(j);
        const auto v=gen::study::coach(i,j);
        check(v);
        CHECK(std::count_if(v.begin(),v.end(),[](const auto& x) {
            return x.material==std::uint32_t(Material::CarPaint) && x.windowId==0x4D455441u;
        })>300);
        mesh_checks::checkValid(v,.28f);
    }
}

TEST_CASE("Saetta spawning is opt-in for coastal traffic and large private villa drives") {
    Rng r(42);
    int seen=0;
    for (int i=0;i<1000;++i) {
        CHECK(gen::pickModel(r,false)!=Model::Saetta);
        seen+=gen::pickModel(r,false,gen::kEstateV8Share)==Model::Saetta;
    }
    CHECK((seen > 240 && seen < 360));
    CHECK(gen::coastalTraffic(350));
    CHECK_FALSE(gen::coastalTraffic(1200));
    gen::Placement home;
    home.type=gen::BuildingType::Villa;
    home.lot={{-18,-18},{18,18}};
    CHECK_FALSE(gen::estateDrive(home));
    home.drive.width=2;
    CHECK(gen::estateDrive(home));
    home.type=gen::BuildingType::Warehouse;
    CHECK_FALSE(gen::estateDrive(home));
}
