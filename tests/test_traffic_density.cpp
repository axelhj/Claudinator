#include "traffic/traffic.hpp"
#include "traffic/lane_sampling.hpp"
#include "spawn_view.hpp"

#include <doctest.h>

namespace {

std::shared_ptr<traffic::Lanes> cityGrid() {
    auto lanes=std::make_shared<traffic::Lanes>();
    for (int z=-190;z<200;z+=20) {
        traffic::Lane lane;
        lane.pts={{-255,z},{255,z}};
        lane.node=int(lanes->nodes.size());
        lanes->nodes.push_back({{255,z},1,0});
        lane.speed=20;
        traffic::measure(lane);
        for (auto c:traffic::laneCells(lane))
            lanes->byCell[grid::key(c)].push_back(int(lanes->lanes.size()));
        lanes->lanes.push_back(lane);
    }
    lanes->cars[grid::key({0,0})]=24;
    lanes->cars[grid::key({0,1})]=6;
    return lanes;
}

}

TEST_CASE("traffic density: repeatable fractional demand retains the local city and rural ratio") {
    phys::World world;
    traffic::Traffic flow(world,42);
    flow.setLanes(cityGrid());
    CHECK(flow.target({0,0})==24);
    CHECK(flow.target({0,1})==6);
    flow.setDensity(300);
    CHECK(flow.target({0,0})==72);
    CHECK(flow.target({0,1})==18);
    flow.setDensity(2000);
    CHECK(flow.target({0,0})==144);
    CHECK(flow.target({0,1})==36);
    flow.setDensity(2);
    int total=0;
    for (int i=0;i<10000;++i) {
        const grid::CellCoord cell{-7214-i,9122};
        const int n=flow.target(cell);
        REQUIRE(n>=0);
        REQUIRE(n<=1);
        CHECK(n==flow.target(cell));
        total+=n;
    }
    CHECK(total>4600);
    CHECK(total<5000);
    flow.setDensity(-20);
    int again=0;
    for (int i=0;i<10000;++i) again+=flow.target({-7214-i,9122});
    CHECK(again==total);
}

TEST_CASE("traffic density: a live city fills beyond 24 then retires only unseen distant cars") {
    phys::World world;
    gen::CellColliders floor;
    floor.cell={0,0};
    floor.triangles={{-512,0,-512},{-512,0,512},{512,0,-512},
                     {512,0,-512},{-512,0,512},{512,0,512}};
    world.addStatic(floor);
    traffic::Traffic flow(world,42);
    flow.setLanes(cityGrid());
    const auto loaded=[](glm::dvec2 p){return glm::length(p)<211.;};
    Camera camera;
    const SpawnView first(camera,1.8f,SpawnView::Mode::Arrival);
    for (int i=0;i<50;++i) flow.populate({},loaded,{},first,16);
    REQUIRE(flow.count()==24);
    flow.setDensity(600);
    for (int i=0;i<200;++i) flow.populate({},loaded,{},first,16);
    REQUIRE(flow.count()==144);
    std::vector<traffic::Obstacle> cars;
    flow.obstacles(cars);
    for (std::size_t i=0;i<cars.size();++i)
        for (std::size_t j=0;j<i;++j) CHECK(glm::distance(cars[i].pos,cars[j].pos)>=10.f);

    const SpawnView visible(camera,1.8f);
    flow.setDensity(2);
    for (int i=0;i<80;++i) flow.populate({},loaded,{},visible,1);
    CHECK(flow.count()<100);
    CHECK(flow.count()>0);
    std::vector<traffic::Obstacle> kept;
    flow.obstacles(kept);
    for (auto& car:cars) {
        const glm::vec3 p{car.pos.x,car.y,car.pos.y};
        if (glm::length(p)>=70.f && visible.hidden(p,6.f)) continue;
        CHECK(std::any_of(kept.begin(),kept.end(),[&](auto& b){return b.pos==car.pos;}));
    }
    flow.setChase(true);
    for (int i=0;i<55;++i) flow.populate({},loaded,{},visible,4);
    REQUIRE(flow.chaser());
    for (int i=0;i<50;++i) flow.populate({},loaded,{},visible,4);
    CHECK(flow.chaser());
}
