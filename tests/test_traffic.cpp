#include "gen/cell.hpp"
#include "gen/parking.hpp"
#include "physics.hpp"
#include "spawn_view.hpp"
#include "traffic/driver.hpp"
#include "traffic/lanes.hpp"
#include "traffic/traffic.hpp"
#include "vehicle.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <cmath>

#include <chrono>

namespace {

const traffic::Lanes& lanes42() {
    static const traffic::Lanes lanes = traffic::buildLanes(plan42());
    return lanes;
}

double distanceToLane(const traffic::Lane& l, glm::dvec2 p) {
    double best = 1e18;
    for (std::size_t i = 1; i < l.pts.size(); ++i) {
        const glm::dvec2 a = l.pts[i - 1], ab = l.pts[i] - a;
        const double t = glm::dot(ab, ab) > 0.0 ? glm::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0, 1.0) : 0.0;
        best = std::min(best, glm::length(a + ab * t - p));
    }
    return best;
}

}              

TEST_CASE("lanes: two-way roads stay right, slip roads are one way, all lanes have links") {
    const auto t0 = std::chrono::steady_clock::now();
    const traffic::Lanes& g = lanes42();
    MESSAGE("lanes built in ", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), " s");
    REQUIRE(g.lanes.size() > 200);
    int roadLanes = 0, stuck = 0;
    for (std::size_t i = 0; i < g.lanes.size(); ++i) {
        const traffic::Lane& l = g.lanes[i];
        REQUIRE(l.pts.size() >= 2);
        CHECK(l.length() > 0.0);
        if (l.link) {                                                              
            REQUIRE(l.next.size() == 1);
            CHECK(glm::length(l.pts.back() - g.lanes[std::size_t(l.next[0])].pts.front()) < 1e-6);
            continue;
        }
        ++roadLanes;
        if (l.next.empty()) ++stuck;
        for (const int n : l.next) CHECK(glm::length(g.lanes[std::size_t(n)].pts.front() - l.pts.back()) < 1e-6);
    }
    CHECK(stuck == 0);
                                                                                            
    for (int i = 0; i < roadLanes;) {
        const auto& a = g.lanes[std::size_t(i++)];
        if (plan42().roads().roads[std::size_t(a.road)].slip) continue;
        REQUIRE(i < roadLanes);
        const auto& b = g.lanes[std::size_t(i++)];
        CHECK(a.road == b.road);
        const double s = a.length() * 0.5;
        const glm::dvec2 d = a.dir(s), right(-d.y, d.x);
        CHECK(glm::dot(b.point(b.length() * 0.5) - a.point(s), right) < 0.0);
    }
}

TEST_CASE("lanes: clear of the cars parked at the kerb; nearest finds the way") {
    const town::Plan& plan = plan42();
    const traffic::Lanes& g = lanes42();
    int checked = 0;
    for (int z = -4; z <= 3; ++z) for (int x = -4; x <= 3; ++x) {
        const grid::CellCoord cell{x, z};
        const glm::dvec2 o = grid::cellOrigin(cell);
        for (const gen::Plant& car : gen::parkCars(plan, cell, gen::planCell(plan, cell))) {
            const glm::dvec2 p(o.x + car.pos.x, o.y + car.pos.z);
            double nearestLane = 1e18;
            for (const traffic::Lane& l : g.lanes)
                if (!l.link) nearestLane = std::min(nearestLane, distanceToLane(l, p));
            if (nearestLane > 10.0) continue;                                     
            CHECK(nearestLane > 1.7);                                           
            ++checked;
        }
    }
    CHECK(checked > 10);

    const traffic::Lane& l = g.lanes[10];
    const glm::dvec2 p = l.point(l.length() * 0.5);
    double s = 0.0;
    CHECK(g.nearest(p + glm::dvec2(0.3, 0.2), l.dir(l.length() * 0.5), 5.0, s) == 10);
    CHECK(s == doctest::Approx(l.length() * 0.5).epsilon(0.05));
}

namespace {

                                                                                            
                                                                           
traffic::Lanes squareLoop(int degree) {
    traffic::Lanes g;
    const glm::dvec2 c[4] = {{-50, -50}, {50, -50}, {50, 50}, {-50, 50}};
    const auto add = [&](std::vector<glm::dvec2> pts, bool link, int node) {
        traffic::Lane l;
        l.pts = std::move(pts);
        l.at.assign(l.pts.size(), 0.0);
        for (std::size_t i = 1; i < l.pts.size(); ++i) l.at[i] = l.at[i - 1] + glm::length(l.pts[i] - l.pts[i - 1]);
        l.link = link, l.node = node, l.speed = link ? 6.0f : 12.0f;
        g.lanes.push_back(l);
    };
    for (int i = 0; i < 4; ++i) {
        g.nodes.push_back({c[(i + 1) % 4], degree, 8.0});
        const glm::dvec2 a = c[i], b = c[(i + 1) % 4], d = glm::normalize(b - a);
        add({a + d * 8.0, b - d * 8.0}, false, i);
    }
    for (int i = 0; i < 4; ++i) {                                                          
        const glm::dvec2 p0 = g.lanes[std::size_t(i)].pts.back(), p1 = g.lanes[std::size_t((i + 1) % 4)].pts.front();
        const glm::dvec2 corner = c[(i + 1) % 4];
        std::vector<glm::dvec2> pts;
        for (int k = 0; k <= 8; ++k) {
            const double t = k / 8.0;
            pts.push_back((1 - t) * (1 - t) * p0 + 2 * (1 - t) * t * corner + t * t * p1);
        }
        add(pts, true, i);
        g.lanes[std::size_t(i)].next = {4 + i};
        g.lanes.back().next = {(i + 1) % 4};
    }
    for (int i = 0; i < 8; ++i) g.byCell[(std::uint64_t(std::uint32_t(-1)) << 32) | std::uint32_t(-1)].push_back(i);
    for (const grid::CellCoord cell : {grid::CellCoord{0, 0}, grid::CellCoord{-1, 0}, grid::CellCoord{0, -1}})
        for (int i = 0; i < 4; ++i)
            g.byCell[(std::uint64_t(std::uint32_t(cell.x)) << 32) | std::uint32_t(cell.z)].push_back(i);
    return g;
}

traffic::Sense sense(const phys::Vehicle& car) {
    const glm::mat4 b = car.body(1.0f);
    traffic::Sense s;
    s.pos = {b[3].x, b[3].z};
    s.forward = glm::normalize(glm::vec2(b[2].x, b[2].z));
    s.speed = car.forwardSpeed();
    s.upright = b[1].y > 0.5f;
    return s;
}

}              

TEST_CASE("driver: laps a loop on its lane, slowing for the corners") {
    const traffic::Lanes g = squareLoop(2);
    phys::World w;
    for (int cx : {-1, 0})
        for (int cz : {-1, 0}) {
            gen::CellColliders c;
            c.cell = {cx, cz};
            c.triangles = {{0, 0, 0}, {0, 0, 256}, {256, 0, 0}, {256, 0, 0}, {0, 0, 256}, {256, 0, 256}};
            w.addStatic(c);
        }
    const glm::dvec2 start = g.lanes[0].point(5.0), d = g.lanes[0].dir(5.0);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {float(start.x), 0.1f, float(start.y)},
                      float(std::atan2(d.x, d.y)));
    traffic::Driver driver(g, 0, 5.0, gen::carSpec(gen::Model::Sedan).wheelbase, 7);
    double worst = 0.0;
    int lanesSeen = 0, last = 0;
    for (int i = 0; i < 60 * 60; ++i) {
        car.drive(driver.update(sense(car), phys::World::kStep), phys::World::kStep);
        w.step();
        car.afterStep();
        CHECK(driver.state() == traffic::DriverState::Cruise);
        if (driver.lane() != last) ++lanesSeen, last = driver.lane();
        const traffic::Lane& l = g.lanes[std::size_t(driver.lane())];
        if (i > 120) worst = std::max(worst, glm::length(l.point(driver.along()) - glm::dvec2(sense(car).pos)));
    }
    MESSAGE("lanes passed ", lanesSeen, ", worst offset ", worst, " m");
    CHECK(lanesSeen >= 9);                                          
    CHECK(worst < 1.5);
}

TEST_CASE("driver: follows, yields at a held junction, recovers from a crash") {
    const traffic::Lanes g = squareLoop(3);
    traffic::Driver d(g, 0, 40.0, 2.75f, 1);
    traffic::Sense s;
    s.pos = glm::vec2(g.lanes[0].point(40.0));
    s.forward = glm::vec2(g.lanes[0].dir(40.0));
    s.speed = 10.0f;
    s.gap = 8.0f, s.gapSpeed = 0.0f;
    phys::DriveInput in = d.update(s, 0.1f);
    CHECK(d.state() == traffic::DriverState::Follow);
    CHECK(in.throttle < 0.0f);           

    traffic::Driver y(g, 0, g.lanes[0].length() - 3.0, 2.75f, 1);                      
    s.gap = 1e9f, s.junctionHeld = true, s.speed = 2.0f;
    s.pos = glm::vec2(g.lanes[0].point(g.lanes[0].length() - 3.0));
    y.update(s, 0.1f);
    CHECK(y.state() == traffic::DriverState::Yield);
    CHECK(y.targetSpeed() < 3.5f);                                         
    s.speed = 0.0f;
    s.pos = glm::vec2(g.lanes[0].point(g.lanes[0].length() - 1.2));
    y.update(s, 0.1f);
    CHECK(y.targetSpeed() < 0.5f);

    s.pos = glm::vec2(g.lanes[0].point(40.0));
    d.update(s, 0.1f);

    s.junctionHeld = false, s.upright = false;
    in = d.update(s, 0.1f);
    CHECK(d.state() == traffic::DriverState::Crashed);
    CHECK(in.handbrake);
    s.upright = true;
    for (int i = 0; i < 30; ++i) in = d.update(s, 0.1f);
    CHECK(d.state() == traffic::DriverState::Recover);
    CHECK(in.throttle < 0.0f);             
    for (int i = 0; i < 20; ++i) d.update(s, 0.1f);
    CHECK(d.state() != traffic::DriverState::Crashed);                   
}

TEST_CASE("traffic: fills the loop round the player and keeps its gaps") {
    phys::World w;
    for (int cx : {-1, 0})
        for (int cz : {-1, 0}) {
            gen::CellColliders c;
            c.cell = {cx, cz};
            c.triangles = {{0, 0, 0}, {0, 0, 256}, {256, 0, 0}, {256, 0, 0}, {0, 0, 256}, {256, 0, 256}};
            w.addStatic(c);
        }
    traffic::Traffic t(w, 3);
    t.setLanes(std::make_shared<const traffic::Lanes>(squareLoop(3)));
    const glm::vec3 player(120.0f, 0.0f, 120.0f);                                    
    const auto loaded = [](glm::dvec2 p) { return std::abs(p.x) < 250.0 && std::abs(p.y) < 250.0; };
    int crashed = 0;
    for (int frame = 0; frame < 60 * 60; ++frame) {
        t.update(player, loaded, {}, phys::World::kStep);
        t.drive(phys::World::kStep);
        w.step();
        t.afterStep();
        if (frame % 60 == 0)
            for (int i = 0; i < t.count(); ++i) crashed += t.driver(i)->state() == traffic::DriverState::Crashed;
    }
    std::vector<traffic::Obstacle> cars;
    t.obstacles(cars);
    MESSAGE(t.count(), " cars, crashed samples ", crashed);
    CHECK(t.count() >= 8);
    CHECK(crashed <= 3);
    for (std::size_t i = 0; i < cars.size(); ++i)
        for (std::size_t j = i + 1; j < cars.size(); ++j) CHECK(glm::distance(cars[i].pos, cars[j].pos) > 3.0f);
}

TEST_CASE("lanes: offset lines survive repeated points and turning back") {
    const std::vector<glm::dvec2> line{{0, 0}, {10, 0}, {10, 0}, {20, 0}, {10, 0}};
    const std::vector<glm::dvec2> out = traffic::offsetLine(line, 2.0);
    REQUIRE(out.size() == 4);
    for (const glm::dvec2& q : out) CHECK((std::isfinite(q.x) && std::isfinite(q.y)));
    CHECK(out[0].y == doctest::Approx(2.0));                                  
}

TEST_CASE("traffic: a chaser comes for the player and catches them standing; called off, it drives on") {
    phys::World w;
    for (int cx : {-1, 0})
        for (int cz : {-1, 0}) {
            gen::CellColliders c;
            c.cell = {cx, cz};
            c.triangles = {{0, 0, 0}, {0, 0, 256}, {256, 0, 0}, {256, 0, 0}, {0, 0, 256}, {256, 0, 256}};
            w.addStatic(c);
        }
    traffic::Traffic t(w, 5);
    t.setLanes(std::make_shared<const traffic::Lanes>(squareLoop(3)));
    const glm::vec3 player(40.0f, 0.0f, 50.0f);                    
    const auto loaded = [](glm::dvec2 p) { return std::abs(p.x) < 250.0 && std::abs(p.y) < 250.0; };
    const auto step = [&] {
        t.update(player, loaded, {}, phys::World::kStep);
        t.drive(phys::World::kStep);
        w.step();
        t.afterStep();
    };
    for (int i = 0; i < 60; ++i) step();
    CHECK_FALSE(t.chaser());
    t.setChase(true);
    float when = -1.0f, closest = 1e9f;
    for (int frame = 0; frame < 60 * 60 && when < 0.0f; ++frame) {
        step();
        if (const auto c = t.chaser()) closest = std::min(closest, glm::distance(*c, glm::vec2(player.x, player.z)));
        if (t.caught()) when = float(frame) / 60.0f;
    }
    MESSAGE("caught after ", when, " s, closest ", closest, " m");
    CHECK(when > 0.0f);
    CHECK(closest > 1.5f);                                                    
    t.setChase(false);
    step();
    CHECK_FALSE(t.caught());
    CHECK_FALSE(t.chaser());                          
}

TEST_CASE("traffic: some cars are taxis; one held up can be taken over, the others not") {
    phys::World w;
    for (int cx : {-1, 0})
        for (int cz : {-1, 0}) {
            gen::CellColliders c;
            c.cell = {cx, cz};
            c.triangles = {{0, 0, 0}, {0, 0, 256}, {256, 0, 0}, {256, 0, 0}, {0, 0, 256}, {256, 0, 256}};
            w.addStatic(c);
        }
    traffic::Traffic t(w, 3);
    t.setLanes(std::make_shared<const traffic::Lanes>(squareLoop(3)));
    const glm::vec3 player(120.0f, 0.0f, 120.0f);
    const auto loaded = [](glm::dvec2 p) { return std::abs(p.x) < 250.0 && std::abs(p.y) < 250.0; };
    std::vector<traffic::Obstacle> block;
    const auto step = [&] {
        t.update(player, loaded, block, phys::World::kStep);
        t.drive(phys::World::kStep);
        w.step();
        t.afterStep();
    };
                                                                           
    std::optional<glm::vec3> taxi;
    float taxiSpeed = 0.0f;
    for (int frame = 0; frame < 120 * 60 && !taxi; ++frame) {
        step();
        std::vector<VehicleDraw> d;
        t.draws(1.0f, d);
        std::vector<traffic::Obstacle> o;                                     
        t.obstacles(o);
        for (std::size_t i = 0; i < d.size(); ++i) {
            const VehicleDraw& v = d[i];
            const glm::vec2 p(v.origin.x, v.origin.z);
            if (glm::length(o[i].vel) < 6.0f) continue;
            const bool straight = (std::abs(std::abs(p.x) - 50.0f) < 4.0f && std::abs(p.y) < 25.0f) ||
                                  (std::abs(std::abs(p.y) - 50.0f) < 4.0f && std::abs(p.x) < 25.0f);
            if (v.model == gen::Model::Taxi && straight)
                taxiSpeed = glm::length(o[i].vel), taxi = glm::vec3(v.origin), block = {{p + glm::normalize(glm::vec2(v.joints[0][2].x, v.joints[0][2].z)) * 10.0f,
                                                      {1.0f, 0.0f}, {0.0f, 0.0f}, 1.0f, 1.0f}};
        }
    }
    REQUIRE(taxi);
    if (taxiSpeed > traffic::Traffic::kJackSpeed + 0.5f)
        CHECK_FALSE(t.takeCar(*taxi + glm::vec3(1.5f, 0.0f, 0.0f), 1.6f));                     
    for (int i = 0; i < 6 * 60; ++i) step();
    const int before = t.count();
    std::vector<VehicleDraw> d;
    t.draws(1.0f, d);
    glm::vec3 stopped(1e9f);
    for (const VehicleDraw& v : d)
        if (v.model == gen::Model::Taxi && glm::distance(glm::vec2(v.origin.x, v.origin.z), block[0].pos) < 14.0f)
            stopped = glm::vec3(v.origin) + glm::vec3(v.joints[0][0]) * 1.4f;                    
    REQUIRE(stopped.x < 1e8f);
    std::optional<traffic::Traffic::Taken> taken = t.takeCar(stopped, 1.6f);
    REQUIRE(taken);
    CHECK(taken->model == gen::Model::Taxi);
    CHECK(taken->paint == gen::kTaxiPaint);
    CHECK(glm::distance(taken->door, stopped) < 1.5f);
    CHECK(t.count() == before - 1);
}

TEST_CASE("traffic: busiest in the home town's centre, quieter in its homes, other cities, towns and out of town") {
    const town::Plan& plan = plan42();
    const int downtown = traffic::trafficAt(plan, grid::kTownCentre);
    CHECK(downtown == traffic::Traffic::kCars);
    int homes = 0, others = 0;
    for (const town::Neighbourhood& h : plan.hoods()) {
        const int n = traffic::trafficAt(plan, h.centre);
        if (h.town == 0 && h.zone == grid::Zone::Residential) {
            CHECK(n < downtown);
            ++homes;
        }
        if (h.town > 0) {
            CHECK(n <= (h.zone == grid::Zone::Downtown ? downtown * 3 / 4 : downtown / 2));                                
            ++others;
        }
    }
    CHECK(homes > 3);
    CHECK(others > 3);
                                                                       
    const grid::CellCoord centre = grid::cellAt(0.0, 0.0);
    CHECK(lanes42().carsAt(centre) == downtown);
    int country = 0;
    for (const auto& [key, n] : lanes42().cars) country += n == 6;
    CHECK(country > 10);
}

TEST_CASE("traffic populates roads visible below a fast aircraft") {
    phys::World world;
    auto graph = std::make_shared<traffic::Lanes>();
    constexpr float size = float(grid::kCellSize);
    for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) {
        gen::CellColliders floor;
        floor.cell = {x, z};
        floor.triangles = {{0, 0, 0}, {0, 0, size}, {size, 0, 0}, {size, 0, 0}, {0, 0, size}, {size, 0, size}};
        world.addStatic(floor);
        const auto start = grid::cellOrigin(floor.cell);
        graph->byCell[grid::key(floor.cell)].push_back(int(graph->lanes.size()));
        traffic::Lane lane;
        lane.pts = {start + glm::dvec2(0, 128), start + glm::dvec2(size, 128)};
        traffic::measure(lane);
        graph->lanes.push_back(std::move(lane));
    }
    Camera camera;
    camera.place({128, 180, 122});
    camera.lookAt({128, 0, 240});
    traffic::Traffic traffic(world, 42);
    traffic.setLanes(graph);
    traffic.populate({128, 180, 122}, [](glm::dvec2) { return true; }, {}, SpawnView(camera, 1.77f), 8, false, true);
    CHECK(traffic.count() >= 3);
}
