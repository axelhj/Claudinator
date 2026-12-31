#include "anim/knife_pose.hpp"
#include "gen/weapon.hpp"
#include "gen/airfield.hpp"
#include "mesh_checks.hpp"
#include "people.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include "weapons.hpp"

#include <doctest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <numbers>
#include <thread>

using weapons::Id;

TEST_CASE("weapon selection cycles owned items and spends ammo at the configured rate") {
    weapons::Inventory inv;
    CHECK(inv.owns(Id::Knife));
    CHECK(inv.selected() == Id::Pistol);
    CHECK_FALSE(inv.select(4));
    CHECK(inv.unavailable() == 4);
    const int ammo = inv.ammo(Id::Pistol);
    REQUIRE(inv.fire(false));
    CHECK(inv.ammo(Id::Pistol) == ammo - 1);
    CHECK_FALSE(inv.fire(false));
    inv.update(1.0f, false);
    CHECK_FALSE(inv.fire(true));
    inv.receive(Id::HeavyPistol);
    CHECK(inv.selected() == Id::HeavyPistol);
    REQUIRE(inv.select(2));
    CHECK(inv.selected() == Id::Pistol);
    REQUIRE(inv.cycle(-1));
    CHECK(inv.selected() == Id::Knife);
    REQUIRE(inv.fire(false));
    CHECK(inv.slash() == 0.0f);
    CHECK(inv.ammo(Id::Knife) == 0);
    inv.update(2.1f, false);
    CHECK(inv.panel() == 0.0f);
    CHECK(inv.slash() == 1.0f);
}

TEST_CASE("weapon keys 1 to 4 cycle owned members of each group and skip missing pickups") {
    weapons::Inventory inv;
    CHECK_FALSE(inv.select(3));
    CHECK(inv.unavailable() == 3);
    CHECK(inv.selected() == Id::Pistol);
    REQUIRE(inv.select(1));
    CHECK(inv.unavailable() == 0);
    CHECK(inv.selected() == Id::Flare);
    REQUIRE(inv.select(1));
    CHECK(inv.selected() == Id::Knife);
    REQUIRE(inv.select(1));
    REQUIRE(inv.selected() == Id::Hands);
    CHECK(inv.fire(false));
    CHECK_FALSE(inv.fire(true));
    inv.update(weapons::spec(Id::Hands).interval / 3.f, false);
    CHECK(inv.punch() == doctest::Approx(1.f));
    inv.update(.4f, false);
    CHECK(inv.punch() == 0.f);
    CHECK(inv.fire(false));
    CHECK(inv.ammo(Id::Hands) == 0);
    REQUIRE(inv.select(1));
    CHECK(inv.selected() == Id::Flare);
    REQUIRE(inv.select(1));
    CHECK(inv.selected() == Id::Knife);
    REQUIRE(inv.select(2));
    CHECK(inv.selected() == Id::Pistol);
    inv.receive(Id::Pump);
    inv.receive(Id::Machine);
    REQUIRE(inv.select(3));
    CHECK(inv.selected() == Id::Pump);
    REQUIRE(inv.select(3));
    CHECK(inv.selected() == Id::Machine);
    REQUIRE_FALSE(inv.select(4));
    CHECK(inv.selected() == Id::Machine);
    for (int i = 0; i < weapons::kCount; ++i) inv.receive(Id(i));
    for (auto id : {Id::Pistol, Id::HeavyPistol, Id::Pistol, Id::Compact, Id::Machine, Id::Pump,
                    Id::Auto, Id::Compact, Id::Rocket, Id::Flame, Id::Rotary, Id::Rocket}) {
        const int group = id <= Id::HeavyPistol ? 2 : id <= Id::Auto ? 3 : 4;
        REQUIRE(inv.select(group));
        CHECK(inv.selected() == id);
    }
    CHECK_FALSE(inv.select(5));
    CHECK(inv.selected() == Id::Rocket);
    REQUIRE(inv.cycle(1));
    CHECK(inv.selected() == Id::Flame);
}

TEST_CASE("minigun spins up before firing and winds down when released") {
    weapons::Inventory inv;
    inv.receive(Id::Rotary);
    CHECK_FALSE(inv.fire(false));
    inv.update(.23f, true);
    CHECK(inv.spin() == doctest::Approx(.5f));
    CHECK_FALSE(inv.fire(true));
    inv.update(.24f, true);
    REQUIRE(inv.fire(true));
    CHECK_FALSE(inv.fire(true));
    inv.update(.4f, false);
    CHECK(inv.spin() == 0.0f);
    CHECK_FALSE(inv.fire(true));
}

TEST_CASE("military aprons have one table with the three special weapons") {
    const auto& plan = plan42();
    const auto supply = weapons::supplies(plan), repeat = weapons::supplies(plan);
    const auto& pickups = supply.pickups;
    REQUIRE(pickups.size() == repeat.pickups.size());
    REQUIRE_FALSE(pickups.empty());
    CHECK(glm::length(glm::dvec2(pickups.front().at.x, pickups.front().at.z) - grid::kTownCentre) == doctest::Approx(18.0));
    for (std::size_t i = 0; i < pickups.size(); ++i) {
        CHECK(pickups[i].id == repeat.pickups[i].id);
        CHECK(pickups[i].at == repeat.pickups[i].at);
        CHECK(pickups[i].tableYaw.has_value() == (pickups[i].id >= Id::Rocket));
    }
    std::size_t tableIndex = 0;
    for (const auto& field : plan.airfields()) {
        if (!field.military) continue;
        REQUIRE(tableIndex < supply.tables.size());
        const auto& table = supply.tables[tableIndex++];
        const glm::dvec2 centre(table.base.x, table.base.z);
        CHECK(field.paved(centre));
        CHECK(glm::distance(centre, field.gate()) < 25.0);
        std::vector<Id> onTable;
        for (const auto& pickup : pickups) {
            const auto local = pickup.at - table.base;
            if (glm::length(glm::dvec2(local.x, local.z)) >= 1.65) continue;
            REQUIRE(pickup.tableYaw);
            CHECK(local.y >= weapons::kTableTop);
            onTable.push_back(pickup.id);
        }
        const std::vector<Id> expected{Id::Rocket, Id::Flame, Id::Rotary};
        CHECK(onTable == expected);
    }
    CHECK(tableIndex == supply.tables.size());
    CHECK(tableIndex > 0);
}

TEST_CASE("starter tables have a reachable place for each of the seven town weapons") {
    const auto site = weapons::starter(plan42());
    REQUIRE(site);
    std::vector<weapons::Pickup> pickups;
    weapons::addStarterPickups(pickups, *site);
    REQUIRE(pickups.size() == std::size_t(Id::Rocket));
    std::array<bool, std::size_t(Id::Rocket)> seen{};
    for (std::size_t i = 0; i < pickups.size(); ++i) {
        const auto& pickup = pickups[i];
        REQUIRE(pickup.tableYaw);
        REQUIRE(pickup.id < Id::Rocket);
        auto& got = seen[std::size_t(pickup.id)];
        CHECK_FALSE(got);
        got = true;
        const auto local = pickup.at - site->tables[i / 4].base;
        CHECK(local.y >= weapons::kTableTop);
        CHECK(glm::length(glm::dvec2(local.x, local.z)) < 1.4);
        CHECK(glm::distance(site->spawn, glm::dvec2(pickup.at.x, pickup.at.z)) < 7.0);
    }
}

TEST_CASE("knife cut travels diagonally between wind-up and follow-through") {
    const auto start = anim::knifePose(.2f), mid = anim::knifePose(.375f), end = anim::knifePose(.55f);
    CHECK(end.offset.x < start.offset.x);
    CHECK(end.offset.y < start.offset.y);
    CHECK(glm::length(mid.offset - (start.offset + end.offset) * .5f) < .00001f);
    CHECK(glm::length(anim::knifePose(0).offset) < .00001f);
    CHECK(glm::length(anim::knifePose(1).offset) < .00001f);
}

TEST_CASE("weapon models keep the original profiles, grips and finishes") {


    constexpr std::array<float, int(Id::Hands)> reach{
        .34f, .1955f, .1955f, .34f, .544f, .544f, .544f, .714f, 1.10f, 1.17f
    };
    for (int i = 0; i < int(Id::Hands); ++i) {
        CAPTURE(i);
        const auto id = Id(i);
        const auto model = gen::weaponParts(id);
        mesh_checks::checkValid(model.body, 0.5f);
        CHECK(model.barrels.empty() == (id != Id::Rotary));
        const auto has = [&](Material material) {
            return std::any_of(model.body.begin(), model.body.end(), [&](const auto& v) {
                return v.material == std::uint32_t(material);
            });
        };
        CHECK(has(Material::Rubber));
        CHECK(has(Material::Aluminum));
        CHECK(has(Material::TrimPaint) == (id == Id::Flame));
        float width = 0.0f, length = 0.0f;
        for (const auto& v : model.body) {
            length = std::max(length, -v.pos.z);
            width = std::max(width, std::abs(v.pos.x));
        }
        for (const auto& v : model.barrels) length = std::max(length, -v.pos.z);
        CHECK(length == doctest::Approx(reach[i]));
        if (id == Id::Rocket) CHECK(width == doctest::Approx(.08f));
        if (id == Id::Flame) CHECK(width == doctest::Approx(.095f));
        if (id == Id::Rotary) CHECK(width == doctest::Approx(.13f));
    }
    const auto fist = gen::weaponParts(Id::Hands);
    mesh_checks::checkValid(fist.body, 0.5f);
    CHECK(fist.barrels.empty());
    for (const auto& v : fist.body)
        CHECK((v.material == std::uint32_t(Material::Skin) || v.material == std::uint32_t(Material::Plaid)));
    const auto table = gen::weaponTable();
    mesh_checks::checkValid(table);
    CHECK(table.front().material == std::uint32_t(Material::FloorBoards));
    CHECK(table.back().material == std::uint32_t(Material::TrimPaint));
}

TEST_CASE("minigun has six muzzles and spins in the local frame of the held weapon") {
    const auto model = gen::weaponParts(Id::Rotary);
    mesh_checks::checkValid(model.barrels, 0.9f);
    constexpr float pi = std::numbers::pi_v<float>;
    for (int i = 0; i < 6; ++i) {
        const float angle = float(i) * pi / 3.0f;
        const glm::vec3 muzzle(.085f * std::cos(angle), .085f * std::sin(angle), -1.17f);
        CHECK(std::any_of(model.barrels.begin(), model.barrels.end(), [&](const Vertex& v) {
            return glm::distance(muzzle, v.pos) < .00001f;
        }));
    }
    const auto hand = glm::rotate(glm::translate(glm::mat4(1), glm::vec3(2, 1, 4)), .7f, glm::vec3(0, 1, 0));
    const weapons::Draw item{Id::Rotary, {}, hand, pi * .5f};
    const auto pose = gen::barrelPose(item);
    CHECK(pose[3] == hand[3]);
    CHECK(glm::distance(pose * glm::vec4(.085f, 0, -1.17f, 1), hand * glm::vec4(0, .085f, -1.17f, 1)) < .00001f);
}

TEST_CASE("military table pickups reach both held weapon views with live spin" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    const People people(plan.seed());
    Play play(plan, &people);
    REQUIRE_FALSE(play.weaponTables().empty());
    const auto centre = play.weaponTables().front().base;
    Camera camera;
    play.spawn({centre.x, centre.z}, 0.0f);
    const auto advance = [&] { play.update({}, {}, 1.0f / 60.0f, camera); };
    for (int i = 0; i < 5000 && !play.settled(); ++i) {
        advance();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(play.settled());
    for (const auto id : {Id::Rocket, Id::Flame, Id::Rotary}) {
        REQUIRE(play.inventory().owns(id));
        play.selectWeapon(4);
        REQUIRE(play.inventory().selected() == id);
        for (const auto view : {CarCamera::View::Behind, CarCamera::View::FirstPerson}) {
            play.cameraKey(view);
            play.setAiming(true);
            play.trigger(id == Id::Rotary);
            advance();
            std::vector<weapons::Draw> draws;
            play.weaponDraws(camera, draws, true);
            REQUIRE_FALSE(draws.empty());
            const auto& held = draws.back();
            CHECK(held.id == id);
            CHECK(play.inventory().ammo(id) == 3000);
            const auto bagCount = std::count_if(draws.begin(), draws.end(), [](const auto& d) {
                return d.visual == weapons::Visual::MilitaryBag;
            });
            CHECK(bagCount == (view == CarCamera::View::FirstPerson ? 0 : 1));
            if (id == Id::Rotary) CHECK(held.barrel > 0.0f);
            if (view == CarCamera::View::FirstPerson) {
                CHECK(glm::distance(held.at, camera.precisePosition()) < 1.0);
                std::vector<glm::mat4> joints;
                glm::dvec3 feet;
                CHECK_FALSE(play.body(feet,joints));
                REQUIRE(play.body(feet,joints,true));
                std::vector<weapons::Draw> external;
                play.weaponDraws(camera,external,true,true);
                REQUIRE_FALSE(external.empty());
                CHECK(external.back().at==feet);
                CHECK(external.back().pose==joints.back());
                CHECK(play.firstPerson());
            } else CHECK(glm::distance(held.at, glm::dvec3(play.drawnFeet())) < .05);
        }
    }
    play.trigger(false);
    play.setAiming(false);
    play.selectWeapon(1);
    REQUIRE(play.inventory().selected() == Id::Flare);
    play.selectWeapon(1);
    REQUIRE(play.inventory().selected() == Id::Knife);
    play.selectWeapon(1);
    REQUIRE(play.inventory().selected() == Id::Hands);
    REQUIRE(play.shoot(camera));
    CHECK(play.lastWeapon() == Id::Hands);
    for (int i = 0; i < 7; ++i) advance();
    std::vector<weapons::Draw> draws;
    play.weaponDraws(camera, draws, true);
    REQUIRE_FALSE(draws.empty());
    CHECK(draws.back().id == Id::Hands);
    play.cameraKey(CarCamera::View::Behind);
    draws.clear();
    play.weaponDraws(camera, draws, true);
    for (const auto& d : draws) CHECK(d.id != Id::Hands);
    CHECK(std::any_of(draws.begin(), draws.end(), [](const auto& d) {
        return d.visual == weapons::Visual::MilitaryBag;
    }));
}

TEST_CASE("aircraft damage: gunfire through an open hangar leaves one burning wreck" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto field=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](const auto& a) {
        return !a.military && glm::length(a.centre)<100000.;
    });
    REQUIRE(field!=plan.airfields().end());
    const auto h=gen::hangarOf(*field);
    const auto stand=gen::aircraftStand(*field);
    const auto from=field->at(h.u,h.front-12.);
    const People people(plan.seed());
    Play play(plan,&people);
    Camera camera;
    play.spawn(from,0.f);
    const auto advance=[&] { play.update({}, {},1.f/60.f,camera); };
    for (int i=0; i<5000 && !play.settled(); ++i) {
        advance();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(play.settled());
    play.selectWeapon(2);
    play.setAiming(true);
    for (int i=0; i<51; ++i) {
        camera.place({from.x,field->height+1.55,from.y});
        camera.lookAt({stand.x,field->height+1.55,stand.y});
        REQUIRE(play.shoot(camera));
        if (i==0) CHECK(std::any_of(play.particles().begin(),play.particles().end(),
                                    [](auto& p){return p.kind==fx::Kind::Spark;}));
        for (const auto& p:play.particles()) CHECK(p.kind!=fx::Kind::Blood);
        for (int step=0;step<18;++step) advance();
        CHECK(play.blasts().size()==(i<49 ? 0u : 1u));
    }
    CHECK(play.health()==1.f);
    std::vector<AircraftDraw> draws;
    play.planes(draws);
    CHECK(std::count_if(draws.begin(),draws.end(),[](auto& d) { return d.burnt; })==1);
}

TEST_CASE("aircraft damage: a direct rocket and a nearby wing blast disable parked fighters") {
    const auto& plan=plan42();
    const auto field=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](auto& a){return a.military;});
    REQUIRE(field!=plan.airfields().end());
    const auto stand=gen::aircraftStand(*field);
    const glm::dvec3 centre(stand.x,field->height+2.,stand.y);
    for (bool direct : {true,false}) {
        phys::World world;
        Planes planes(world,plan);
        planes.update(centre,[](glm::dvec2) { return true; });
        JPH::BodyID body;
        glm::vec3 hit;
        REQUIRE(world.castRay(glm::vec3(centre)+glm::vec3(0,6,0),{0,-1,0},8.f,body,hit));
        REQUIRE(world.userData(body)==phys::tag::kAircraft);
        const glm::vec3 side(field->along.x,0.f,field->along.y);
        planes.blast(direct ? hit : glm::vec3(centre)+10.f*side,9.f,direct ? body : JPH::BodyID());
        CHECK(planes.takeParkedCrash().has_value()==!direct);
        CHECK_FALSE(planes.takeParkedCrash());
        CHECK_FALSE(planes.takeCrash());
        CHECK_FALSE(planes.enter(centre));
        std::vector<fx::Source> fires;
        planes.fires(fires);
        REQUIRE(fires.size()==1);
        CHECK(fires[0].fire>0.f);
    }
}
