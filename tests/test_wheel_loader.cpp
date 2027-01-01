#include "cars.hpp"
#include "gen/wheel_loader.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>

namespace {
constexpr auto loader=gen::Model::WheelLoader;
}

TEST_CASE("wheel loaders occupy one bay each at the quarry rim and floor across streaming seams") {
    for (double yaw:{0.,.72,2.1,4.3}) {
        const terrain::Quarry site{61,{255.7,-.5},{std::sin(yaw),std::cos(yaw)},145.,31.,112.,4.,4};
        int rim=0,pit=0;
        for (int x=-2;x<=3;++x) for (int z=-2;z<=2;++z) {
            const grid::CellCoord cell{x,z};
            std::vector<gen::Plant> cars;
            gen::loader::park(cars,site,cell);
            for (const auto& p:cars) {
                REQUIRE(p.model==loader);
                const auto at=grid::cellOrigin(cell)+glm::dvec2(p.pos.x,p.pos.z);
                CHECK(grid::cellAt(at.x,at.y)==cell);
                CHECK(std::cos(p.yaw-yaw)>.999);
                const bool low=p.pos.y==site.floor();
                if (low) ++pit; else ++rim;
                CHECK(p.pos.y==(low ? site.floor() : site.top));
                for (double x:{-1.6,1.6}) for (double z:{-2.,2.}) {
                    const auto wheel=at+x*site.right()+z*site.inward;
                    CHECK(site.surface(wheel,119.).height==doctest::Approx(p.pos.y));
                }
            }
        }
        CHECK(rim==1);
        CHECK(pit==1);
    }
}

TEST_CASE("wheel loader has a glazed cab with opening doors, a separate steering wheel and lugged tyres") {
    CHECK(gen::isCar(loader));
    const auto spec=gen::carSpec(loader);
    CHECK(spec.mass>=4000.f);
    CHECK(spec.wheelR>.8f);
    const auto near=gen::carMesh(loader,0);
    const auto far=gen::carMesh(loader,1);
    mesh_checks::checkValid(near,.3f);
    mesh_checks::checkValid(far,.3f);
    CHECK(near.size()>far.size()*2);
    const auto parts=gen::carParts(loader,true,true);
    for (const auto* p:{&parts.body,&parts.doors[0],&parts.doors[1],&parts.steering})
        mesh_checks::checkValid(*p,.3f);
    mesh_checks::checkValid(gen::carWheel(loader),.3f);
    const auto eye=gen::carEye(loader);
    const auto hub=gen::carSteeringFrame(loader,0)[3];
    CHECK(eye.y>hub.y+gen::steeringRim(loader)+.1f);
    CHECK(eye.z<hub.z);
    CHECK(eye.y<gen::carCabin(loader).seat.y+gen::carCabin(loader).headroom);
}

TEST_CASE("wheel loader can be taken from its bay, driven, turned, braked and reversed on dirt") {
    phys::World world;
    gen::CellColliders floor;
    floor.boxes.push_back({{0,-1,150},{150,1,210}});
    floor.cars.push_back({loader,{22,0,9},0.f,1.f,{.96f,.53f,.045f}});
    world.addStatic(floor);
    Cars cars(world);
    cars.addCell(floor);
    REQUIRE(cars.enter({24,0,9}));
    REQUIRE(cars.drivenModel()==loader);
    auto& car=*cars.driven();
    const auto run=[&](phys::DriveInput input,int frames) {
        input.asphalt=false;
        for (int i=0;i<frames;++i) {
            car.drive(input,phys::World::kStep);
            world.step();
            car.afterStep();
        }
    };
    run({},60);
    REQUIRE(car.wheelsOnGround()==4);
    run({.throttle=1.f},900);
    const auto speed=car.forwardSpeed()*3.6f;
    CAPTURE(speed); CAPTURE(car.rpm()); CAPTURE(car.gear());
    CHECK(speed>32.f);
    CHECK(speed<46.f);
    run({.brake=true},180);
    CHECK(glm::length(car.velocity())<.2f);
    run({.throttle=-1.f},180);
    CHECK(car.forwardSpeed()<-.8f);
    run({.brake=true},120);
    const auto start=car.position();
    run({.throttle=1.f,.steer=.55f,.keys=true},180);
    CHECK(car.position().x<start.x-1.f);
    CHECK(car.wheelsOnGround()>=3);
    CHECK(car.body(1.f)[1].y>.85f);
    cars.leave();
    cars.dropCell(floor.cell);
    cars.addCell(floor);
    CHECK_FALSE(cars.enter({24,0,9}));
}

TEST_CASE("wheel loader climbs a steep gravel ramp from a standing start without digging in") {
    phys::World world;
    gen::CellColliders floor;
    floor.cell={};
    const auto at=[](float x,float z) { return glm::vec3(x,std::max(z*.18f,0.f),z); };
    for (float z:{-250.f,0.f}) {
        const auto a=at(-30,z),b=at(-30,z+250),c=at(30,z+250),d=at(30,z);
        floor.triangles.insert(floor.triangles.end(),{a,b,d,d,b,c});
    }
    world.addStatic(floor);
    phys::Vehicle car(world,gen::carSpec(loader),{0,.05,-9},0.f);
    const auto run=[&](phys::DriveInput input,int frames) {
        input.asphalt=false;
        for (int i=0;i<frames;++i) {
            car.drive(input,phys::World::kStep);
            world.step();
            car.afterStep();
        }
    };
    run({},60);
    run({.throttle=1.f},360);
    CHECK(car.position().z>12.f);
    run({.brake=true},180);
    const auto stop=car.position().z;
    CHECK(glm::length(car.velocity())<.2f);
    run({.throttle=1.f},300);
    CHECK(car.position().z>stop+10.f);
    CHECK(car.wheelsOnGround()>=3);
}
