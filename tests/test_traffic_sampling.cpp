#include "traffic/lane_sampling.hpp"
#include "gen/parking.hpp"
#include "traffic/traffic.hpp"
#include "spawn_view.hpp"
#include "shared_plan.hpp"
#include <doctest.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>

namespace {
traffic::Lane longLane(double z) {
    traffic::Lane lane;
    lane.pts = {{-100000, z}, {100000, z}};
    lane.speed = 24;
    traffic::measure(lane);
    return lane;
}
std::shared_ptr<traffic::Lanes> graph() {
    auto lanes = std::make_shared<traffic::Lanes>();
    lanes->lanes.push_back(longLane(0));
    lanes->lanes[0].node = 0;
    lanes->nodes.push_back({{100000, 0}, 1, 0});
    for (const auto cell : traffic::laneCells(lanes->lanes[0]))
        lanes->byCell[grid::key(cell)].push_back(0);
    lanes->cars[grid::key({0, 0})] = 6;
    return lanes;
}
void road(phys::World &world) {
    gen::CellColliders floor;
    floor.cell = {0, 0};
    floor.triangles = {{-512, 0, -512}, {-512, 0, 512}, {512, 0, -512},
                       {512, 0, -512},  {-512, 0, 512}, {512, 0, 512}};
    world.addStatic(floor);
}
}
TEST_CASE("traffic long lanes index middle cells and sample local arcs") {
    const auto lane = longLane(0);
    const auto cells = traffic::laneCells(lane);
    for (int x : {-200, -1, 0, 200})
        CHECK(std::find(cells.begin(), cells.end(), grid::CellCoord{x, 0}) != cells.end());
    for (int i = 0; i < 100; ++i) {
        const auto arc = traffic::localLaneArc(lane, {-128, -10}, {128, 10}, float(i) / 99);
        REQUIRE(arc);
        const auto p = lane.point(*arc);
        CHECK(p.x >= -128.00001);
        CHECK(p.x <= 128.00001);
        CHECK(p.y == 0);
    }
    CHECK_FALSE(traffic::localLaneArc(lane, {-128, 10}, {128, 20}, .5f));
    traffic::Lane diagonal;
    diagonal.pts = {{-512, -512}, {512, 512}};
    traffic::measure(diagonal);
    const auto diagonalCells = traffic::laneCells(diagonal);
    for (int x = -2; x <= 2; ++x)
        CHECK(std::find(diagonalCells.begin(), diagonalCells.end(), grid::CellCoord{x, x}) != diagonalCells.end());
}
TEST_CASE("traffic on sparse highways spawns locally with spacing and loaded coverage") {
    phys::World world;
    road(world);
    traffic::Traffic flow(world, 42);
    flow.setLanes(graph());
    const auto loaded = [](glm::dvec2 p) { return glm::length(p) < 210; };
    for (int i = 0; i < 200; ++i)
        flow.update({0, 0, 0}, loaded, {}, 0);
    CHECK(flow.count() == 6);
    std::vector<traffic::Obstacle> cars;
    flow.obstacles(cars);
    for (std::size_t i = 0; i < cars.size(); ++i) {
        CHECK(glm::length(cars[i].pos) >= traffic::Traffic::kSpawnNear);
        CHECK(glm::length(cars[i].pos) <= traffic::Traffic::kSpawnFar);
        for (std::size_t j = 0; j < i; ++j)
            CHECK(glm::distance(cars[i].pos, cars[j].pos) > 15);
    }
}
TEST_CASE("driving permits distant visible traffic but on-foot view guard remains") {
    const auto count = [](bool driving, SpawnView::Mode mode = SpawnView::Mode::Gameplay) {
        phys::World world;
        road(world);
        traffic::Traffic flow(world, 42);
        flow.setLanes(graph());
        Camera camera;
        camera.pos = {0, 2, 0};
        camera.yaw = 1.57079632679f;
        SpawnView view(camera, 16.0f / 9.0f, mode);
        const auto loaded = [](glm::dvec2 p) { return p.x > 0 && glm::length(p) < 210; };
        for (int i = 0; i < 200; ++i)
            flow.populate({0, 0, 0}, loaded, {}, view, 1, driving);
        std::vector<traffic::Obstacle> cars;
        flow.obstacles(cars);
        for (const auto &car : cars)
            if (mode == SpawnView::Mode::Gameplay) CHECK(car.pos.x >= 170);
        return flow.count();
    };
    CHECK(count(false) == 0);
    CHECK(count(true) > 0);
    CHECK(count(false, SpawnView::Mode::Arrival) > 0);
    CHECK(count(false, SpawnView::Mode::DebugFlight) > 0);
}

TEST_CASE("driving near traffic requires complete opaque concealment") {
    const auto count = [](float wallHeight, float halfWidth) {
        phys::World world;
        road(world);
        JPH::BodyCreationSettings wall(new JPH::BoxShape({.5f, wallHeight * .5f, halfWidth}),
                                       {40, wallHeight * .5f, 0}, JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                       phys::layers::kStatic);
        world.bodies().CreateAndAddBody(wall, JPH::EActivation::DontActivate);
        traffic::Traffic flow(world, 42);
        flow.setLanes(graph());
        Camera camera;
        camera.pos = {0, 2, 0};
        camera.yaw = 1.57079632679f;
        SpawnView view(camera, 16.0f / 9.0f);
        const auto loaded = [](glm::dvec2 p) { return p.x > 70 && p.x < 150; };
        for (int i = 0; i < 200; ++i)
            flow.populate({0, 0, 0}, loaded, {}, view, 1, true);
        return flow.count();
    };
    CHECK(count(2, 20) == 0);
    CHECK(count(6, .5f) == 0);
    CHECK(count(6, 20) > 0);
}

TEST_CASE("traffic: sensing cost with parked cars and people near a busy road") {
    phys::World world;
    road(world);
    traffic::Traffic flow(world,42);
    auto lanes=graph();
    lanes->lanes.push_back(longLane(20.));
    lanes->lanes[1].node=0;
    for(const auto cell:traffic::laneCells(lanes->lanes[1])) lanes->byCell[grid::key(cell)].push_back(1);
    lanes->cars[grid::key({0,0})]=20;
    flow.setLanes(lanes);
    const auto loaded=[](glm::dvec2 p){ return glm::length(p)<210.; };
    std::vector<traffic::Obstacle> others;
    for(int i=0;i<80;++i) {
        const bool car=i<40;
        others.push_back({{float(i%40)*10-200,car?5.f:-7.f},{1,0},{},car?2.3f:.4f,car?1.f:.4f,.9f});
    }
    for(int i=0;i<500 && flow.count()<20;++i) flow.update({},loaded,{},0);
    REQUIRE(flow.count()>=10);
    if(!std::getenv("TOWN_TEST_METRICS")) return;
    constexpr int n=2000;
    for(int j=0;j<4;++j) {
        const auto start=std::chrono::steady_clock::now();
        for(int i=0;i<n;++i) flow.update({},loaded,others,0,true);
        const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        MESSAGE("traffic with ",flow.count()," drivers and 80 roadside obstacles ",elapsed*1.e6/n," us/update");
    }
}

TEST_CASE("motorway passing: wait for space in both lanes and never pass on ramps or into turns") {
    auto l=longLane(0.);
    l.motorway=true;
    std::vector<traffic::Obstacle> cars{
        {{0,0},{1,0},{22,0},2,1,1},
        {{38,0},{1,0},{16,0},2,1,1},
        {{-40,-3.5},{1,0},{36,0},2,1,1}
    };
    traffic::Passing pass;
    auto move=[&](float x) {
        cars[0].pos.x=x;
        pass.assess(l,100000.+x,cars,0,.05f);
    };
    move(0);
    CHECK_FALSE(pass.active());
    cars[2].pos.x=28;
    move(0);
    CHECK_FALSE(pass.active());
    cars[2].y+=8;
    l.link=true;
    move(0);
    CHECK_FALSE(pass.active());
    l.link=false;
    l.motorway=false;
    move(0);
    CHECK_FALSE(pass.active());
    l.motorway=true;
    l.pts={{-100000,0},{100,0},{100,400}};
    traffic::measure(l);
    move(0);
    CHECK_FALSE(pass.active());
    l.pts={{-100000,0},{240,0}};
    traffic::measure(l);
    move(0);
    CHECK_FALSE(pass.active());
    l.pts.back().x=1000;
    traffic::measure(l);
    cars[1].vel.x=0;
    move(0);
    CHECK_FALSE(pass.active());
    cars[1].vel.x=21;
    move(0);
    CHECK_FALSE(pass.active());
    cars[1].vel.x=16;
    cars[1].pos.x=15;
    move(0);
    CHECK_FALSE(pass.active());
    cars[1].pos.x=38;
    move(0);
    REQUIRE(pass.active());
    CHECK(pass.offset(100026.)==doctest::Approx(1.75));
    cars[0].pos.y=-3.5;
    cars[1].pos.x=70;
    move(70);
    CHECK(pass.offset(100070.)==doctest::Approx(3.5));
    cars[1].vel.x=31;
    move(93);
    CHECK_FALSE(pass.returning());
    cars[1].vel.x=16;
    move(94);
    CHECK(pass.returning());
    move(147);
    CHECK_FALSE(pass.active());
    cars[0].pos.y=0;
    cars[1].pos.x=185;
    move(147);
    CHECK_FALSE(pass.active());
}

TEST_CASE("motorway passing: physical cars pass on the inside and resume the outer lane") {
    phys::World w;
    road(w);
    auto g=graph();
    g->lanes[0].motorway=true;
    const auto spec=gen::carSpec(gen::Model::Sedan);
    phys::Vehicle car(w,spec,{-375.,.1,0.},1.57079633f);
    phys::Vehicle lead(w,spec,{-318.,.1,0.},1.57079633f);
    traffic::Driver a(*g,0,99625.,spec.wheelbase,7),b(*g,0,99682.,spec.wheelbase,9);
    a.motorwayStyle(false,1);
    b.motorwayStyle(true,1);
    const auto read=[](phys::Vehicle& v) {
        const auto body=v.body(1.f);
        traffic::Sense s;
        s.forward=glm::normalize(glm::vec2(body[2].x,body[2].z));
        s.pos={body[3].x,body[3].z};
        s.speed=v.forwardSpeed();
        return s;
    };
    const auto obs=[](traffic::Sense s) {
        return traffic::Obstacle{s.pos,s.forward,s.forward*s.speed,2.4f,1.f,1.f};
    };
    constexpr float dt=phys::World::kStep;
    bool passed=false,back=false;
    float minClearance=100,peak=0;
    for(int i=0;i<36*60;++i) {
        auto sa=read(car),sb=read(lead);
        const std::array cars{obs(sa),obs(sb)};
        a.considerPass(cars,0,dt);
        if(sa.pos.x>sb.pos.x) passed=true;
        if(std::abs(sa.pos.x-sb.pos.x)<5) minClearance=std::min(minClearance,sb.pos.y-sa.pos.y);
        peak=std::max(peak,-sa.pos.y);
        if(passed && sa.pos.x>sb.pos.x+15 && !a.passing() && std::abs(sa.pos.y)<.25f) { back=true; break; }
        if(sa.pos.x>480) break;
        car.drive(a.update(sa,dt),dt);
        lead.drive(b.update(sb,dt),dt);
        w.step();
        car.afterStep();
        lead.afterStep();
        REQUIRE(a.state()!=traffic::DriverState::Crashed);
    }
    MESSAGE("pass lateral separation ",minClearance," m, maximum shift ",peak," m");
    CHECK(passed);
    CHECK(back);
    CHECK(minClearance>3.f);
    CHECK(peak<3.95f);
}

TEST_CASE("motorway passing: spawned traffic can overtake while following real obstacles") {
    int passes=0;
    for (int seed=41; seed<=44; ++seed) {
        phys::World w;
        road(w);
        auto lanes=graph();
        lanes->lanes[0].motorway=true;
        traffic::Traffic flow(w,seed);
        flow.setLanes(lanes);
        const auto loaded=[](glm::dvec2 p){return std::abs(p.x)<490.;};
        for(int i=0;i<200;++i) flow.update({},loaded,{},0);
        REQUIRE(flow.count()==6);
        constexpr float dt=phys::World::kStep;
        bool started=false;
        for(int i=0;i<17*60;++i) {
            flow.update({std::max(0.f,i*dt-4.f)*18.f,0,0},loaded,{},dt,true);
            for(int j=0;j<flow.count();++j) {
                if(flow.driver(j)->passing()) started=true;
            }
            flow.drive(dt);
            w.step();
            flow.afterStep();
        }
        passes+=started;
    }
    MESSAGE("spawn groups with a pass ",passes);
    CHECK(passes>0);
}

TEST_CASE("motorway passing: generated highways offer usable passing lanes away from ramps") {
    const auto& plan=plan42();
    const auto graph=traffic::buildLanes(plan);
    int stretches=0;
    for(const auto& lane:graph.lanes) {
        if(!lane.motorway) continue;
        REQUIRE_FALSE(lane.link);
        REQUIRE(lane.road>=0);
        const auto& road=plan.roads().roads.at(lane.road);
        CHECK(road.kind==town::RoadKind::Highway);
        CHECK_FALSE(road.slip);
        for(double s=30.;s+300.<lane.length();s+=100.) {
            const glm::vec2 f(lane.dir(s));
            const std::array<traffic::Obstacle,2> cars{{
                {glm::vec2(lane.point(s)),f,f*22.f,2,1,1},
                {glm::vec2(lane.point(s+38.)),f,f*16.f,2,1,1}
            }};
            traffic::Passing pass;
            pass.assess(lane,s,cars,0,.05f);
            if(pass.active()) {
                ++stretches;
                break;
            }
        }
    }
    MESSAGE(stretches," motorway lanes with a passing opportunity");
    CHECK(stretches>0);
}

TEST_CASE("traffic mix includes road bikes, all car classes and more coastal Saettas") {
    Rng r(481);
    std::array<int,gen::kModelCount> seen{};
    int inlandV8 = 0;
    for (int i = 0; i < 10000; ++i) {
        ++seen[int(gen::pickTrafficModel(r,true))];
        inlandV8 += gen::pickTrafficModel(r,false) == gen::Model::Saetta;
    }
    CHECK(inlandV8 == 0);
    CHECK(seen[int(gen::Model::Saetta)] > 600);
    CHECK(seen[int(gen::Model::Saetta)] < 900);
    CHECK(seen[int(gen::Model::CafeBike)] > 500);
    CHECK(seen[int(gen::Model::CruiserBike)] > 400);
    for (int i=int(gen::Model::Sedan); i<=int(gen::Model::CoupeShort); ++i)
        if (i != int(gen::Model::Taxi)) CHECK(seen[i] > 100);
}

TEST_CASE("traffic motorcycles carry one rider, use the lane graph and can be taken over") {
    phys::World world;
    road(world);
    const auto lanes = graph();
    Camera camera;
    camera.place({0, 3, 0});
    camera.lookAt({100, 0, 0});
    const SpawnView view(camera, 1.77f, SpawnView::Mode::Arrival);
    int bikes = 0, autos = 0, sport = 0, standard = 0;
    for (unsigned seed=0; seed<128; ++seed) {
        traffic::Traffic flow(world, seed);
        flow.setLanes(lanes);
        flow.populate({0,0,0}, [](glm::dvec2) { return true; }, {}, view, 48);
        std::vector<VehicleDraw> draws;
        std::vector<traffic::Traffic::Seat> seats;
        flow.draws(1.f, draws);
        flow.seats(1.f, seats);
        int riders = 0;
        for (const auto& d : draws) {
            CHECK(d.rider == gen::isBike(d.model));
            if (!d.rider) { ++autos; continue; }
            ++riders;
            auto taken = flow.takeCar(glm::vec3(d.origin), 1.f);
            REQUIRE(taken);
            CHECK(taken->model == d.model);
            CHECK(taken->vehicle->spec().model == d.model);
            CHECK(taken->paint == d.paint);
            if (d.model==gen::Model::CafeBike) {
                const bool red=d.paint==gen::kScarlet || d.paint==gen::kCrimson;
                CHECK(taken->vehicle->spec().maxRpm==(red ? 12400.f : 10200.f));
                if (red) ++sport;
                else ++standard;
            }
        }
        CHECK(seats.size() + riders == draws.size());
        bikes += riders;
    }
    MESSAGE("traffic bikes ",bikes,", café standard ",standard,", sport ",sport);
    CHECK(bikes > 0);
    CHECK(sport > 0);
    CHECK(standard > 0);
    CHECK(autos > 50);
}
