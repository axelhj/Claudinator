#include "follow_camera.hpp"
#include "gen/building.hpp"
#include "gen/airfield.hpp"
#include "gen/cell.hpp"
#include "physics.hpp"
#include "plan.hpp"
#include "play.hpp"
#include "player.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <chrono>
#include <cmath>
#include <numbers>
#include <thread>

using phys::Player;

namespace {

gen::CellColliders ground(std::vector<glm::vec3> extra = {}, std::vector<gen::ColliderBox> boxes = {}) {
    gen::CellColliders c;
    c.triangles = {{0, 0, 0}, {0, 0, 100}, {100, 0, 0}, {100, 0, 0}, {0, 0, 100}, {100, 0, 100}};
    c.triangles.insert(c.triangles.end(), extra.begin(), extra.end());
    c.boxes = std::move(boxes);
    return c;
}

std::vector<glm::vec3> ramp(float degrees) {
    const float run = 20.0f, rise = run * std::tan(degrees * std::numbers::pi_v<float> / 180.0f);
    const glm::vec3 a{40, 0, 50}, b{60, 0, 50}, c{60, rise, 30}, d{40, rise, 30};
    return {a, b, c, a, c, d};
}

bool settle(Play& play, Camera& camera, int attempts=6000, int delay=10) {
    for (int i=0;i<attempts && !play.settled();++i) {
        play.update({}, {}, 1.f/60.f, camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(delay));
    }
    return play.settled();
}

void run(phys::World& w, Player& p, const phys::PlayerInput& in, float seconds) {
    for (int i = 0; i < int(seconds / phys::World::kStep); ++i) {
        p.step(in, phys::World::kStep);
        w.step();
    }
}

}              

TEST_CASE("player: runs where asked, faces it, jumps") {
    phys::World w;
    w.addStatic(ground());
    w.step();
    Player p(w, {50, 0.05f, 50});
    run(w, p, {}, 0.5f);
    CHECK(p.onGround());
    CHECK(p.feet().y == doctest::Approx(0.0f).epsilon(0.05));

    run(w, p, {{0.0f, -1.0f}}, 2.0f);              
    CHECK(p.feet().z < 50.0f - 7.0f);
    CHECK(std::abs(p.feet().x - 50.0f) < 0.1f);
    CHECK(p.yaw() == doctest::Approx(0.0f).epsilon(0.01));
    CHECK(glm::length(p.velocity()) == doctest::Approx(Player::kRunSpeed).epsilon(0.05));

    run(w, p, {{1.0f, 0.0f}}, 1.0f);                                        
    CHECK(p.yaw() == doctest::Approx(std::numbers::pi_v<float> * 0.5f).epsilon(0.02));

    phys::PlayerInput jump;
    jump.jump = true;
    run(w, p, jump, phys::World::kStep);
    run(w, p, {}, 0.3f);
    CHECK(p.feet().y > 0.8f);
    run(w, p, {}, 1.5f);
    CHECK(p.onGround());
}

TEST_CASE("player: steps up a kerb, climbs 30 degrees, stopped by 60") {
    SUBCASE("kerb") {
        gen::ColliderBox kerb;                                  
        kerb.centre = {50, 0.075f, 35};
        kerb.half = {10, 0.075f, 5};
        phys::World w;
        w.addStatic(ground({}, {kerb}));
        w.step();
        Player p(w, {50, 0.05f, 45});
        run(w, p, {{0.0f, -1.0f}}, 2.0f);
        CHECK(p.feet().z < 37.0f);
        CHECK(p.feet().y == doctest::Approx(0.15f).epsilon(0.05));
    }
    for (const float degrees : {30.0f, 60.0f}) {
        CAPTURE(degrees);
        phys::World w;
        w.addStatic(ground(ramp(degrees)));
        w.step();
        Player p(w, {50, 0.05f, 55});
        run(w, p, {{0.0f, -1.0f}}, 4.0f);
        if (degrees < Player::kMaxSlope) CHECK(p.feet().y > 4.0f);
        else CHECK(p.feet().y < 1.0f);
    }
}

TEST_CASE("porch: the player walks up the steps onto the deck, and the rails stop them") {
    gen::Placement pl;
    pl.type = gen::BuildingType::Victorian;
    pl.lot = {{-8.0f, -20.0f}, {8.0f, 20.0f}};
    pl.centre = {50.0f, 50.0f};
    pl.footing = -0.3f;
    std::vector<gen::LocalBox> porch;
    for (std::uint64_t seed = 1; seed < 200; ++seed) {
        pl.seed = seed;
        porch = gen::porchBoxes(gen::randomBuilding(pl.type, seed, pl.lot, 0).victorian);
        if (porch.size() > 2 && porch[0].max.x - porch[1].max.x > 1.0f) break;
    }
    REQUIRE(porch.size() > 2);
    const gen::LocalBox deck = porch[0], top = porch[1];
    REQUIRE(deck.max.y > 0.4f);
    for (std::size_t i = 1; i < porch.size() && porch[i].min.y <= 0.0f; ++i)               
        CHECK(porch[i - 1].max.y - porch[i].max.y < Player::kStepUp);

    const std::vector<gen::ColliderBox> boxes = gen::buildingBoxes(pl);
    REQUIRE(boxes.size() == porch.size() + 1);
    phys::World w;
    w.addStatic(ground({}, boxes));
    w.step();
    const float x = 50.0f + (top.min.x + top.max.x) * 0.5f;
    Player p(w, {x, 0.05f, 50.0f + deck.max.z + 2.5f});
    run(w, p, {{0.0f, -1.0f}}, 2.0f);                             
    CHECK(p.feet().y == doctest::Approx(deck.max.y).epsilon(0.05));
    CHECK(p.feet().z < 50.0f + deck.max.z - 0.3f);
    run(w, p, {{1.0f, 0.0f}}, 2.0f);                                    
    CHECK(p.feet().x < 50.0f + deck.max.x - 0.3f);
    run(w, p, {{0.0f, 1.0f}}, 2.0f);                                      
    CHECK(p.feet().z < 50.0f + deck.max.z - 0.3f);
    CHECK(p.feet().y == doctest::Approx(deck.max.y).epsilon(0.05));
}

TEST_CASE("follow camera: swings behind the run, not when running at it") {
    FollowCamera cam;
    cam.snap({0, 0, 0}, 0.0f);
    const float half = std::numbers::pi_v<float> * 0.5f;
    for (int i = 0; i < 300; ++i) cam.update({0, 0, 0}, {5, 0, 0}, half, {}, 1.0f / 60.0f, {});
    CHECK(cam.yaw == doctest::Approx(half).epsilon(0.05));

    FollowCamera toward;
    toward.snap({0, 0, 0}, 0.0f);
    for (int i = 0; i < 300; ++i) toward.update({0, 0, 0}, {0, 0, 5}, 0.0f, {}, 1.0f / 60.0f, {});
    CHECK(toward.yaw == doctest::Approx(0.0f));

    FollowCamera looked;
    looked.snap({0, 0, 0}, 0.0f);
    looked.update({0, 0, 0}, {5, 0, 0}, half, {100, 0}, 1.0f / 60.0f, {});
    const float after = looked.yaw;
    for (int i = 0; i < 20; ++i) looked.update({0, 0, 0}, {5, 0, 0}, half, {}, 1.0f / 60.0f, {});
    CHECK(looked.yaw == doctest::Approx(after));
}

TEST_CASE("follow camera: re-centres after standing still, focus leads and lags") {
    FollowCamera cam;
    cam.snap({0, 0, 0}, 0.0f);
    cam.update({0, 0, 0}, {}, 0.0f, {0, -200}, 1.0f / 60.0f, {});            
    for (int i = 0; i < 60; ++i) cam.update({0, 0, 0}, {}, 1.0f, {}, 1.0f / 60.0f, {});
    CHECK(cam.yaw == doctest::Approx(0.0f));            
    for (int i = 0; i < 900; ++i) cam.update({0, 0, 0}, {}, 1.0f, {}, 1.0f / 60.0f, {});
    CHECK(cam.yaw == doctest::Approx(1.0f).epsilon(0.02));
    CHECK(cam.pitch == doctest::Approx(FollowCamera::kPitch).epsilon(0.02));

    FollowCamera lag;
    lag.snap({0, 0, 0}, 0.0f);
    lag.update({0, 0, -5}, {0, 0, -5}, 0.0f, {}, 0.1f, {});
    CHECK(lag.focus.z < 0.0f);
    CHECK(lag.focus.z > -5.0f);                       
    for (int i = 0; i < 120; ++i) lag.update({0, 0, -5}, {0, 0, -5}, 0.0f, {}, 1.0f / 60.0f, {});
    CHECK(lag.focus.z < -5.0f - 0.5f * FollowCamera::kLead * 5.0f);                        
}

TEST_CASE("follow camera: pulls in at once, eases back out") {
    FollowCamera cam;
    cam.snap({0, 0, 0}, 0.0f);
    float wall = 2.0f;
    const FollowCamera::Cast cast = [&](glm::vec3, glm::vec3, float maxDist) {
        return std::min(wall, maxDist);
    };
    cam.update({0, 0, 0}, {}, 0.0f, {}, 1.0f / 60.0f, cast);
    CHECK(cam.distance == doctest::Approx(2.0f));
    wall = 100.0f;
    cam.update({0, 0, 0}, {}, 0.0f, {}, 0.1f, cast);
    CHECK(cam.distance < 2.5f);
    for (int i = 0; i < 600; ++i) cam.update({0, 0, 0}, {}, 0.0f, {}, 1.0f / 60.0f, cast);
    CHECK(cam.distance == doctest::Approx(FollowCamera::kDistance).epsilon(0.02));
}

TEST_CASE("follow camera: aiming moves in over the right shoulder and holds the yaw") {
    FollowCamera cam;
    cam.snap({0, 0, 0}, 0.0f);
    cam.aiming = true;
    const float half = std::numbers::pi_v<float> * 0.5f;
    for (int i = 0; i < 120; ++i) cam.update({0, 0, 0}, {5, 0, 0}, half, {}, 1.0f / 60.0f, {});
    CHECK(cam.yaw == doctest::Approx(0.0f));                            
    CHECK(cam.distance == doctest::Approx(FollowCamera::kAimDistance).epsilon(0.05));
    CHECK(cam.eye().x > 0.4f);                                               
    cam.aiming = false;
    for (int i = 0; i < 600; ++i) cam.update({0, 0, 0}, {}, 0.0f, {}, 1.0f / 60.0f, {});
    CHECK(cam.distance == doctest::Approx(FollowCamera::kDistance).epsilon(0.02));
}

TEST_CASE("play: a new spawn (Tab back from flying) puts the player there, far from the last") {
    const town::Plan& plan = plan42();
    Play play(plan, nullptr);
    Camera camera;
    play.spawn({-1612.0, -823.0}, 0.0f);                                
    REQUIRE(settle(play,camera));
    CHECK(glm::distance(glm::vec2(play.drawnFeet().x, play.drawnFeet().z), glm::vec2(-1612.0f, -823.0f)) < 1.0f);
    play.spawn({0.0, 30.0}, 1.0f);                           
    REQUIRE(settle(play,camera));
    CHECK(glm::distance(glm::vec2(play.drawnFeet().x, play.drawnFeet().z), glm::vec2(0.0f, 30.0f)) < 1.0f);
    CHECK(play.yaw() == doctest::Approx(1.0f).epsilon(0.05));

    const glm::vec3 chest = play.drawnFeet() + glm::vec3(0, 1.15f, 0);
    CHECK_FALSE(play.hitByShot(chest + glm::vec3(0, 0, 1), {1, 0, 0}, 3.0f, .7f));
    REQUIRE(play.hitByShot(chest + glm::vec3(0, 0, 1), {0, 0, -1}, 3.0f, .7f));
    CHECK(play.health() == doctest::Approx(.3f));
    play.hurtPlayer(.8f);
    play.hurtPlayer(.8f);
    CHECK(play.deaths() == 1);
    CHECK(play.down());
    for (int i = 0; i < 54; ++i) play.update({}, {}, 1.0f / 60.0f, camera);
    CHECK(play.deathFade() == 1.0f);
    CHECK(play.health() == 0.0f);
    for (int i = 0; i < 300 && play.health() <= 0.0f; ++i) {
        play.update({}, {}, 1.0f / 60.0f, camera);
        if (!play.spawned()) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE(settle(play,camera));
    CHECK(play.health() == 1.0f);
    CHECK(play.deaths() == 1);
    CHECK(glm::length(glm::vec2(play.drawnFeet().x, play.drawnFeet().z)) < 100.0f);
}

TEST_CASE("play: a pending spawn loads its destination while an aircraft is at altitude") {
    const auto& plan = plan42();
    REQUIRE(plan.station().has_value());
    Play play(plan, nullptr);
    Camera camera;
    play.spawn(plan.station()->pad(), 0.0f);
    REQUIRE(settle(play,camera));
    REQUIRE(play.toggleCar());
    const auto* aircraft = play.plane();
    REQUIRE(aircraft != nullptr);

    const auto pad = plan.station()->pad();
    auto& bodies = play.world().bodies();
    bodies.SetPosition(aircraft->id(), JPH::RVec3(pad.x, 1000.0, pad.y), JPH::EActivation::Activate);
    play.update({}, {}, 1.0f / 30.0f, camera);
    REQUIRE(aircraft->altitude() > 150.0f);

    SUBCASE("a hard aircraft impact is fatal without a high speed ejection") {
        bodies.SetLinearVelocity(aircraft->id(), JPH::Vec3(0, 0, 100));
        play.update({}, {}, phys::World::kStep, camera);
        bodies.SetLinearVelocity(aircraft->id(), JPH::Vec3::sZero());
        play.update({}, {}, phys::World::kStep, camera);
        REQUIRE(play.plane() == aircraft);
        CHECK(play.health() == 0.0f);
        CHECK(play.deaths() == 1);
        for (int i = 0; i < 15; ++i) play.update({}, {}, 1.f / 60.f, camera);
        CHECK(play.deathFade() > 0.f);
        CHECK(play.plane() == aircraft);
    }
    SUBCASE("a new spawn loads its colliders and releases the aircraft") {
        const glm::dvec2 destination(-1612.02, -823.04);
        play.spawn(destination, 0.0f);
        REQUIRE(settle(play,camera));
        CHECK_FALSE(play.flying());
        CHECK(glm::distance(glm::dvec2(play.drawnFeet().x, play.drawnFeet().z), destination) < 0.02);
    }
    SUBCASE("bailing out over water outside the region still simulates the fall") {
        const double edge = plan.bounds().half().x;
        CHECK(plan.island().ground({edge+100., 0.}) < 0.);
        bodies.SetPosition(aircraft->id(), JPH::RVec3(edge + 100.0, 20.0, 0.0), JPH::EActivation::Activate);
        play.update({}, {}, 1.0f / 30.0f, camera);
        REQUIRE(play.toggleCar());
        for (int i = 0; i < 300 && play.health() > 0.0f; ++i) play.update({}, {}, 1.0f / 60.0f, camera);
        CHECK(play.deaths() == 1);
    }
}

TEST_CASE("play: shooting a fighter tyre from the apron deflates that wheel") {
    const auto& plan = plan42();
    const auto base = std::find_if(plan.airfields().begin(), plan.airfields().end(),
                                   [](const town::Airfield& field) { return field.military; });
    REQUIRE(base != plan.airfields().end());
    const auto hangar = gen::hangarOf(*base);
    const auto centre = base->at(hangar.u, hangar.front - 25.0);
    const glm::dvec2 right(-base->side.y, base->side.x);
    const auto at = centre + right * 6.0 + base->side;
    Play play(plan, nullptr);
    Camera camera;
    play.spawn(at, 0.0f);
    REQUIRE(settle(play,camera,2500,2));
    std::vector<AircraftDraw> planes;
    play.planes(planes);
    REQUIRE_FALSE(planes.empty());
    const auto& plane = planes.front();
    REQUIRE(plane.craft == gen::Craft::Fighter);
    const auto wheel = gen::craftWheel(gen::craftSpec(plane.craft), 1);
    const auto axle = plane.origin + glm::dvec3(plane.joints[3 + 1] * glm::vec4(wheel.axle(), 1));
    camera.place(glm::dvec3(play.drawnFeet()) + glm::dvec3(0, 1.4, 0));
    camera.lookAt(glm::vec3(axle));
    play.setAiming(true);
    REQUIRE(play.shoot(camera));
    planes.clear();
    play.planes(planes);
    REQUIRE_FALSE(planes.empty());
    CHECK(glm::length(glm::vec3(planes.front().joints[4][1])) == doctest::Approx(phys::Aircraft::kFlatRadius));
    CHECK(glm::length(glm::vec3(planes.front().joints[5][1])) == doctest::Approx(1.0f));
}

TEST_CASE("start: the player is put on the sidewalk nearest the plaza, off every carriageway") {
    const town::Plan& plan = plan42();
    for (const glm::dvec2 from : {glm::dvec2(0.0), glm::dvec2(-800.0, -530.0)}) {
        float yaw = 0.5f;
        const glm::dvec2 p = Play::onSidewalk(plan, from, yaw);
        CHECK(std::cos(yaw - 0.5f) > 0.0f);                                                 
        CHECK(glm::length(p - from) > 1.0);
        CHECK(glm::length(p - from) < 400.0);
        bool onWalk = false;
        for (const town::Road& r : plan.roads().roads)
            for (std::size_t k = 1; k < r.pts.size(); ++k) {
                const double d = town::segmentDistance(p, r.pts[k - 1], r.pts[k]);
                CHECK(d > r.width * 0.5);
                onWalk = onWalk || (r.sidewalk >= 1.0 && d < r.width * 0.5 + r.sidewalk);
            }
        CHECK(onWalk);
    }
}

TEST_CASE("play opens a real building's front door and restores outside collision on exit") {
    const town::Plan& plan = plan42();
    std::optional<gen::InteriorPlan> building;
    double best = 1e9;
    for (const int z : {-1, 0})
        for (const int x : {-1, 0}) {
            const grid::CellCoord cell{x, z};
            for (const auto& b : gen::planCell(plan, cell)) {
                if (b.type != gen::BuildingType::Office && b.type != gen::BuildingType::Loft) continue;
                auto p = gen::interiorPlan(b, grid::cellOrigin(cell));
                if (!p) continue;
                const double distance = glm::length(glm::dvec2(p->origin.x, p->origin.z));
                if (distance < best) building = std::move(p), best = distance;
            }
        }
    REQUIRE(building);
    const auto& p=*building;
    const auto entrance = p.world(p.door + glm::vec3(0, 0, 1.35f));
    Play play(plan, nullptr);
    Camera camera;
    play.spawn({entrance.x, entrance.z}, std::atan2(-p.front.x, p.front.y));
    REQUIRE(settle(play,camera,3000,8));
    REQUIRE(play.toggleInterior());
    const auto line = [&](glm::vec2 move, int frames) {
        for (int i=0;i<frames;++i) play.update({.move=move},{},1.f/60.f,camera);
    };
    SUBCASE("the interaction key only jumps through glass already broken by a shot") {
        const auto& f=p.floors.front();
        const auto bays=repeatAlong(f.bounds.size().x-2*f.facade.corner,f.facade.bay);
        line(-p.front,29);
        line({p.front.y,-p.front.x},int(bays.step*12.f));
        line({},24);
        REQUIRE(play.insideBuilding());
        REQUIRE(play.toggleInterior());
        line({},12);
        REQUIRE(play.insideBuilding());
        REQUIRE(play.interior()->broken.empty());
        camera.place(glm::dvec3(play.drawnFeet())+glm::dvec3(0,1.4,0));
        camera.lookAt(camera.precisePosition()+glm::dvec3(p.front.x,0,p.front.y));
        play.setAiming(true);
        REQUIRE(play.shoot(camera));
        REQUIRE(play.interior()->broken.size()==1);
        REQUIRE_FALSE(play.particles().empty());
        for (const auto& particle : play.particles()) CHECK(particle.kind==fx::Kind::Glass);
        play.setAiming(false);
        REQUIRE(play.toggleInterior());
        line({},90);
    }
    SUBCASE("walk back through the door") {
        line(-p.front,84);
        CHECK(play.insideBuilding());
        CHECK(glm::abs(play.drawnFeet().y-float(p.origin.y+p.door.y))<.2f);
        line(p.front,150);
    }
    CHECK_FALSE(play.insideBuilding());
    CHECK(play.interior()==nullptr);
    JPH::BodyID body;
    glm::vec3 hit;
    const glm::vec3 from(p.world(p.door + glm::vec3(0, 1.15f, 1.0f)));
    CHECK(play.world().castRay(from, {-p.front.x, 0, -p.front.y}, 2.0f, body, hit));
}
