#include "gen/airport_carts.hpp"
#include "gen/airfield.hpp"
#include "anim/human.hpp"
#include "mesh_checks.hpp"
#include "people.hpp"
#include "play.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <chrono>
#include <thread>

namespace {
using gen::Model;
constexpr Model carts[]{Model::GoKart,Model::GolfCart};
}

TEST_CASE("airport carts belong to red widebody gate bays, even across a cell seam") {
    town::Airfield field;
    field.width=60.;
    field.height=28.;
    for (double length:{1200.,3200.,3600.,4400.}) for (bool military:{true,false}) {
        field.length=length;
        field.military=military;
        field.centre={-gen::cart::kBays,7.-field.apronTo()};
        std::vector<gen::Plant> cars;
        for (int x:{-1,0}) gen::cart::park(cars,field,{x,0});
        if (length<4000. || military) {
            CHECK(cars.empty());
            continue;
        }
        REQUIRE(cars.size()==2);
        CHECK(cars[0].model==Model::GolfCart);
        CHECK(cars[1].model==Model::GoKart);
        for (const auto& c:cars) {
            CHECK(c.pos.x>=0);
            CHECK(c.pos.x<grid::kCellSize);
            CHECK(c.pos.y==doctest::Approx(field.height+gen::kApronLift));
            CHECK(std::cos(c.yaw)<-.999f);
            const auto stand=gen::cart::stand(field,c.model);
            CHECK(glm::distance(stand,field.gate())<13.);
            CHECK(field.paved(stand,-1.5));
        }
    }
}

TEST_CASE("airport carts have separate wheels and controls, clear eye positions and lighter far models") {
    for (auto model:carts) {
        CAPTURE(int(model));
        REQUIRE(gen::isCar(model));
        CHECK_FALSE(gen::isBike(model));
        const auto s=gen::carSpec(model);
        CHECK(s.model==model);
        const auto parked=gen::carMesh(model,0), distant=gen::carMesh(model,1);
        const auto moving=gen::carParts(model,true,true);
        mesh_checks::checkValid(parked);
        mesh_checks::checkValid(distant);
        mesh_checks::checkValid(moving.body);
        mesh_checks::checkValid(moving.steering);
        mesh_checks::checkValid(gen::carWheel(model));
        MESSAGE("Cart triangles near / far ",parked.size()/3," / ",distant.size()/3);
        CHECK(distant.size()*2<parked.size());
        CHECK(moving.doors[0].empty());
        CHECK(moving.doors[1].empty());
        glm::vec3 lo(1e6f),hi(-1e6f);
        for (const auto& v:parked) {
            lo=glm::min(lo,v.pos);
            hi=glm::max(hi,v.pos);
        }
        MESSAGE("Cart bounds ",lo.y,"..",hi.y,", width ",hi.x-lo.x,", length ",hi.z-lo.z);
        CHECK(std::abs(lo.y)<.002f);
        CHECK(std::abs(hi.y-2.f*s.half.y)<.035f);
        CHECK(std::abs(hi.x-lo.x-s.width)<.05f);
        CHECK(std::abs(hi.z-lo.z-s.length)<.05f);
        const auto wheel=gen::carSteeringFrame(model,0);
        const auto eye=gen::carEye(model);
        CHECK(eye.y>wheel[3].y+gen::steeringRim(model)+.1f);
        CHECK(eye.z<wheel[3].z);
        CHECK(eye.y<gen::carCabin(model).seat.y+gen::carCabin(model).headroom);
    }
}

TEST_CASE("airport carts pull away, brake, reverse and turn on four tyres") {
    constexpr float dt=phys::World::kStep;
    for (auto model:carts) {
        CAPTURE(int(model));
        phys::World world;
        gen::CellColliders floor;
        floor.boxes.push_back({{0,-1,150},{150,1,210}});
        world.addStatic(floor);
        phys::Vehicle car(world,gen::carSpec(model),{0,.01,0},0.f);
        const auto run=[&](phys::DriveInput input,int frames) {
            for (int i=0;i<frames;++i) {
                car.drive(input,dt);
                world.step();
                car.afterStep();
            }
        };
        run({},60);
        CHECK(car.wheelsOnGround()==4);
        run({.throttle=1.f},900);
        const auto speed=car.forwardSpeed()*3.6f;
        MESSAGE("Cart speed ",speed," km/h at ",car.rpm()," rpm");
        CHECK(speed>(model==Model::GoKart ? 64.f : 29.f));
        CHECK(speed<(model==Model::GoKart ? 74.f : 34.f));
        CHECK(car.gear()==1);
        run({.brake=true},180);
        CHECK(glm::length(car.velocity())<.2f);
        run({.throttle=-1.f},120);
        CHECK(car.forwardSpeed()<-.8f);
        run({.brake=true},120);
        const auto start=car.position();
        const glm::vec3 left(car.body(1.f)[0]);
        run({.throttle=1.f,.steer=.55f,.keys=true},180);
        CHECK(glm::dot(left,car.position()-start)<-1.f);
        CHECK(car.wheelsOnGround()>=3);
        CHECK(car.body(1.f)[1].y>.85f);
    }
}

TEST_CASE("both airport vehicles are visible, boardable and drivable at the real red gate") {
    const auto& plan=plan42();
    const auto airport=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](const auto& a) {
        return a.widebodyAirport();
    });
    REQUIRE(airport!=plan.airfields().end());
    People people(42);
    Play play(plan,&people);
    Camera camera;
    for (auto model:carts) {
        CAPTURE(int(model));
        const auto at=gen::cart::stand(*airport,model);
        const auto side=model==Model::GoKart ? 1.15 : -1.15;
        play.spawn(at+side*airport->along,0.f);
        for (int i=0;i<5000 && !play.settled();++i) {
            play.update({}, {},1.f/60.f,camera);
            std::this_thread::sleep_for(std::chrono::milliseconds(6));
        }
        REQUIRE(play.settled());
        REQUIRE(play.toggleCar());
        REQUIRE(play.driving());
        REQUIRE(play.car()->spec().model==model);
        REQUIRE_FALSE(play.hiddenCars().empty());
        play.setDrive({.throttle=1.f});
        for (int i=0;i<180;++i) play.update({}, {},1.f/60.f,camera);
        CHECK(play.speed()>2.f);
        CHECK(glm::distance(at,glm::dvec2(play.car()->position().x,play.car()->position().z))>4.f);
        std::vector<glm::mat4> joints;
        glm::dvec3 feet;
        REQUIRE(play.body(feet,joints));
        REQUIRE(joints.size()==people.rig(0).joints.size()+1);
        // Compare the actual skinned driver with the moving vehicle frame.
        const auto frame=play.car()->visualBody(play.world().alpha());
        const auto rest=anim::humanJoints(people.look(0).build);
        const auto local=[&](int i) {
            const auto part=glm::vec3(joints[i]*glm::vec4(rest[i],1));
            return glm::transpose(glm::mat3(frame))*(glm::vec3(feet)-glm::vec3(frame[3])+part);
        };
        const auto wheel=gen::carSteeringFrame(model,play.car()->steering());
        for (int i=0;i<2;++i) {
            const auto wrist=local(i ? anim::bone::HandR : anim::bone::HandL);
            const auto target=glm::vec3(wheel*glm::vec4((i ? -1.f : 1.f)*gen::steeringRim(model),0,-.02f,1));
            CHECK(glm::distance(wrist,target)<.07f);
            const float ankle=local(i ? anim::bone::FootR : anim::bone::FootL).y;
            CHECK(std::abs(ankle-gen::carCabin(model).floor-.12f)<.05f);
        }
        play.setDrive({.brake=true});
        for (int i=0;i<120;++i) play.update({}, {},1.f/60.f,camera);
        REQUIRE(play.toggleCar());
        CHECK_FALSE(play.driving());
        CHECK_FALSE(play.boarding());
        REQUIRE(play.toggleCar());
        REQUIRE(play.driving());
        CHECK(play.car()->spec().model==model);
        REQUIRE(play.toggleCar());
    }
}
