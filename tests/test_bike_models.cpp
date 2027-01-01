#include "gen/motorcycle.hpp"
#include "cars.hpp"
#include "car_camera.hpp"
#include "renderer_parked.hpp"
#include "mesh_checks.hpp"
#include "steering_scenarios.hpp"

#include <doctest.h>

namespace {
int verticesNear(const gen::Out& mesh, glm::vec3 centre, float radius) {
    return int(std::count_if(mesh.begin(),mesh.end(),[&](const Vertex& v) {
        return glm::distance(v.pos,centre)<radius;
    }));
}
}

TEST_CASE("close motorcycle bodies add controls, engine and seat trim without changing the ordinary mesh") {
    for (auto model : {gen::Model::CafeBike,gen::Model::CruiserBike,gen::Model::SuperBike}) {
        CAPTURE(model);
        const auto ordinary=gen::carParts(model,false).body;
        const auto near=gen::carParts(model,false,true).body;
        CHECK(near.size()>ordinary.size()*2);
        CHECK(ordinary.size()==gen::bike::mesh(model,false).size());
        CHECK(near.size()<110000);
        mesh_checks::checkValid(near,.35f);
        mesh_checks::checkValid(gen::bike::rider(model,true),.65f);
        const auto grip=model==gen::Model::CruiserBike ? glm::vec3(.374f,1.234f,.211f) : glm::vec3(.374f,1.05f,.288f);
        for (auto point : {grip,gen::carCabin(model).seat,glm::vec3(.19f,.445f,.01f)}) {
            CHECK(verticesNear(near,point,.16f)>verticesNear(ordinary,point,.16f)+150);
        }
        const auto parked=gen::plantMesh(model,gen::kBikeDetailLod);
        CHECK(parked.size()==near.size()+gen::bike::wheel(model,false,true).size()+
                            gen::bike::wheel(model,true,true).size()+gen::bike::detail::needle().size());
        CHECK(gen::plantMesh(model,0).size()==gen::carMesh(model,1).size());
    }
}

TEST_CASE("a taken display bike hides just its own parked slot at both detail levels") {
    gen::CellColliders cell;
    cell.cell={0,0};
    cell.cars={{gen::Model::SuperBike,{24,0,24}},{gen::Model::SuperBike,{22,0,24}}};
    const auto instances=gen::packPlants(cell.cars);
    REQUIRE(instances.groups.size()==2);
    for (const auto& group : instances.groups) {
        CHECK(group.count==1);
        CHECK(group.lo==group.hi);
    }
    phys::World world;
    Cars cars(world);
    cars.addCell(cell);
    REQUIRE(cars.enter({24,.2f,24}));
    REQUIRE(cars.hidden().size()==1);
    CHECK(cars.hidden().front()==glm::dvec3(24,0,24));
    vk::DrawUniforms uniforms{};
    const glm::dvec3 origin(20,0,20);
    for (const auto& group : instances.groups) {
        parkedSlots(uniforms,group,{},origin,cars.hidden());
        CHECK(uniforms.uParkedCar);
        CHECK(uniforms.uHiddenSlotCount==int(group.lo.x==24.f));
        if (uniforms.uHiddenSlotCount) CHECK(uniforms.uHiddenSlots.front().value==glm::vec4(4,0,4,0));
    }
    std::vector<VehicleDraw> draws;
    cars.draws(1,draws);
    REQUIRE(draws.size()==1);
    CHECK(draws.front().joints[1][3].x==0.f);
    CHECK(draws.front().joints[3][3].x==0.f);
}

TEST_CASE("close motorcycle tyres, rotors and driveline rotate around the original axle") {
    for (auto model : {gen::Model::CafeBike,gen::Model::CruiserBike,gen::Model::SuperBike})
    for (bool rear : {false,true}) {
        CAPTURE(model); CAPTURE(rear);
        const auto wheel=gen::bike::wheel(model,rear,true);
        const auto ordinary=gen::bike::wheel(model,rear);
        CHECK(wheel.size()>ordinary.size()*2);
        CHECK(wheel.size()<55000);
        mesh_checks::checkValid(wheel,.7f);
        float radius=0.f;
        for (const auto& v : wheel) radius=std::max(radius,glm::length(glm::vec2(v.pos.y,v.pos.z)));
        CHECK(std::abs(radius-gen::carSpec(model).wheelR)<.002f);
    }
}

TEST_CASE("motorcycle steering parts leave no stationary duplicates at either detail level") {
    for (auto model : {gen::Model::CafeBike,gen::Model::CruiserBike,gen::Model::SuperBike})
    for (bool detailed : {false,true}) {
        CAPTURE(model); CAPTURE(detailed);
        gen::study::BikeFront parts;
        const auto frame=gen::bike::mesh(model,false,detailed,&parts);
        const auto grip=gen::bike::arm(model,true,1).grip;
        CHECK(verticesNear(parts.bars,grip,.085f)>0);
        CHECK(verticesNear(frame,grip,.085f)==0);
        const float z=gen::carSpec(model).wheelbase*.5f;
        CHECK(verticesNear(parts.axle,{0,.705f,z},.12f)>0);
        CHECK(verticesNear(parts.fork,{.114f,.335f,z},.07f)>0);
        CHECK(frame.size()+parts.bars.size()+parts.fork.size()+parts.axle.size()==
              gen::bike::mesh(model,false,detailed).size());
        gen::bike::RiderArms arms;
        const auto rider=gen::bike::rider(model,detailed,&arms);
        CHECK(verticesNear(arms.hands,grip,.07f)>0);
        CHECK(verticesNear(rider,grip,.07f)==0);
    }
}

TEST_CASE("the raked front assembly follows the steered axle through spin, lean and suspension travel") {
    using namespace gen::bike;
    for (auto model : {gen::Model::CafeBike,gen::Model::CruiserBike,gen::Model::SuperBike})
    for (float yaw : {-.5f,0.f,.5f}) for (float travel : {-.105f,.065f}) {
        CAPTURE(model); CAPTURE(yaw); CAPTURE(travel);
        const auto base=glm::rotate(glm::mat4(1),1.2f,glm::vec3(0,1,0));
        const auto body=sprungBody(base,{.23f,-.58f});
        const glm::vec3 hub(0,.335f,gen::carSpec(model).wheelbase*.5f);
        const auto at=glm::translate(body,hub+glm::vec3(0,travel,0));
        const auto wheel=glm::rotate(at,yaw,glm::vec3(0,1,0));
        auto spinning=glm::rotate(wheel,2.1f,glm::vec3(1,0,0));
        setFlat(spinning,.1f,.235f);
        const auto pose=frontPose(model,body,spinning);
        const auto rest=frontPose(model,body,wheel);
        CHECK(pose.wheel[3]==wheel[3]);
        CHECK(pose.wheel[0].w==.1f);
        CHECK(pose.wheel[1].w==.235f);
        const auto tilted=glm::transpose(glm::mat3(body))*glm::vec3(pose.wheel[0]);
        CHECK(std::abs(std::atan2(-tilted.z,tilted.x)-yaw)<.0001f);
        CHECK(glm::distance(tilted,glm::vec3(pose.bars[0]))<.0001f);
        for (int i=0;i<4;++i) {
            CHECK(glm::distance(rest.axle[i],pose.axle[i])<.0001f);
            CHECK(glm::distance(rest.bars[i],pose.bars[i])<.0001f);
        }
        CHECK(glm::distance(body*pose.axle*glm::vec4(hub,1),wheel[3])<.0001f);
        for (float side : {-1.f,1.f}) {
            const glm::vec4 root(hub+glm::vec3(side*.114f,0,0),1);
            const glm::vec4 tip(side*.114f,1.04f,model==gen::Model::CruiserBike ? .355f : .43f,1);
            CHECK(glm::distance(pose.fork*root,pose.axle*root)<.0001f);
            CHECK(glm::distance(pose.fork*tip,pose.bars*tip)<.0001f);
            for (bool cockpit : {true,false}) {
                const auto bind=arm(model,cockpit,side);
                const auto joints=armPose(bind,pose.bars,cockpit);
                const glm::vec4 wrist(bind.wrist(),1),elbow(bind.elbow,1);
                CHECK(glm::distance(joints.lower*wrist,pose.bars*wrist)<.0001f);
                CHECK(glm::distance(joints.lower*elbow,joints.upper*elbow)<.0001f);
            }
        }
    }
}

TEST_CASE("riders walk the bike backwards in neutral at walking pace") {
    for (auto model:{gen::Model::CafeBike,gen::Model::CruiserBike,gen::Model::SuperBike}) {
        CAPTURE(model);
        phys::World world;
        steering_test::runway(world);
        phys::Vehicle bike(world,gen::carSpec(model),{0,.25,0},0.f);
        steering_test::accelerate(world,bike,0.f);
        for (int i=0;i<240;++i) steering_test::step(world,bike,{.throttle=-1.f,.keys=true});
        CHECK(bike.forwardSpeed()<-1.f);
        CHECK(bike.forwardSpeed()>-1.6f);
        CHECK(bike.pushingBike());
        CHECK(bike.load()==0.f);
        CHECK(bike.gear()==0);
        for (int i=0;i<120;++i) steering_test::step(world,bike,{.throttle=1.f,.keys=true});
        CHECK_FALSE(bike.pushingBike());
        CHECK(bike.forwardSpeed()>2.f);
        steering_test::step(world,bike,{.throttle=-1.f,.keys=true});
        CHECK_FALSE(bike.pushingBike());
    }
}

TEST_CASE("live motorcycle steering reaches the handlebars in both directions") {
    phys::World world;
    steering_test::runway(world);
    constexpr auto model=gen::Model::SuperBike;
    phys::Vehicle bike(world,gen::carSpec(model),{0,.25,0},0.f);
    steering_test::accelerate(world,bike,3.f);
    for (float side : {1.f,-1.f}) {
        for (int i=0;i<36;++i) steering_test::step(world,bike,{.steer=side,.keys=true});
        const auto frame=bike.body(1.f,bike.precisePosition());
        std::array<glm::mat4,4> wheels;
        bike.wheelJoints(frame,wheels.data());
        const auto pose=gen::bike::frontPose(model,sprungBody(frame,bike.renderSway()),wheels[0]);
        CHECK(pose.bars[0].z*side>.4f);
        CHECK(glm::distance(pose.wheel[3],wheels[0][3])<.0001f);
    }
}

TEST_CASE("rider shifts keep the jacket on the saddle and both hands on the grips") {
    using namespace gen::bike;
    for (auto model:{gen::Model::CafeBike,gen::Model::CruiserBike,gen::Model::SuperBike}) {
        RiderArms parts;
        const auto seated=rider(model,false,&parts);
        CHECK(verticesNear(seated,riderHead(model),.18f)==0);
        CHECK(verticesNear(parts.torso,riderHead(model),.18f)>0);
        const auto waist=glm::vec4(saddle(model)+glm::vec3(0,.154f,0),1);
        for (auto shift:{glm::vec2{1,0},glm::vec2{-1,0},glm::vec2{0,1},glm::vec2{0,-1}}) {
            const auto pose=torsoPose(model,shift);
            CHECK(glm::distance(pose*waist,waist)<.0001f);
            const auto offset=viewShift(model,shift);
            CHECK(offset.x*shift.x+offset.z*shift.y>.075f);
            for (float side:{-1.f,1.f}) for (bool cockpit:{true,false}) {
                const auto armBind=arm(model,cockpit,side);
                const auto bars=glm::rotate(glm::mat4(1),side*.4f,glm::vec3(0,1,0));
                const auto joints=armPose(armBind,bars,cockpit,pose);
                const glm::vec4 wrist(armBind.wrist(),1),elbow(armBind.elbow,1),shoulder(armBind.shoulder,1);
                CHECK(glm::distance(joints.lower*wrist,bars*wrist)<.0001f);
                if (cockpit) continue;
                CHECK(glm::distance(joints.lower*elbow,joints.upper*elbow)<.0001f);
                CHECK(glm::distance(joints.upper*shoulder,pose*shoulder)<.0001f);
            }
        }
    }
}

TEST_CASE("lateral rider weight shifts move independently from steering and ease back to centre") {
    phys::World world;
    steering_test::runway(world);
    phys::Vehicle bike(world,gen::carSpec(gen::Model::CafeBike),{0,.25,0},0.f);
    steering_test::accelerate(world,bike,15.f);
    for (float side:{1.f,-1.f,0.f}) {
        const auto start=bike.riderShift();
        steering_test::step(world,bike,{.keys=true,.leanSide=side});
        CHECK(bike.riderShift(0)==start);
        CHECK(std::abs(bike.riderShift().x-side)>.5f);
        for (int i=0;i<24;++i) steering_test::step(world,bike,{.keys=true,.leanSide=side});
        CHECK(std::abs(bike.riderShift().x-side)<.03f);
        CHECK(bike.steering()==0.f);
        CHECK(bike.renderSway().y==0.f);
    }
}

TEST_CASE("cockpit rider sits behind the tank with articulated sleeves and anchored gloves") {
    using namespace gen::bike;
    for (auto model:{gen::Model::CafeBike,gen::Model::CruiserBike,gen::Model::SuperBike}) {
        RiderArms parts;
        const auto seated=rider(model,true,&parts);
        const auto hips=riderHips(model,true);
        CHECK(hips.z==doctest::Approx(saddle(model).z-.30f));
        CHECK(verticesNear(seated,hips,.17f)>0);
        CHECK(verticesNear(seated,riderHips(model,false),.09f)==0);
        for (float side:{-1.f,1.f}) {
            const auto bind=arm(model,true,side);
            const float original=model==gen::Model::CruiserBike ? .317f : .359f;
            CHECK(verticesNear(parts.upper[side>0],bind.elbow,.08f)>0);
            CHECK(glm::distance(bind.wrist(),bind.elbow)>original);
            CHECK(glm::distance(bind.wrist(),bind.elbow)<1.2f*original);
            CHECK(verticesNear(parts.lower[side>0],bind.elbow,.08f)>0);
            for (float yaw:{-.52f,0.f,.52f}) for (float lean:{-1.f,0.f,1.f}) {
                CAPTURE(model); CAPTURE(side); CAPTURE(yaw); CAPTURE(lean);
                const glm::mat4 body(1);
                const auto wheel=glm::rotate(body,yaw,glm::vec3(0,1,0));
                const auto bars=frontPose(model,body,wheel).bars;
                const glm::vec2 shift(0,lean);
                const auto pose=armPose(bind,bars,true,torsoPose(model,shift));
                const auto elbow=pose.lower*glm::vec4(bind.elbow,1);
                const auto wrist=pose.lower*glm::vec4(bind.wrist(),1);
                CarCamera cam;
                cam.select(CarCamera::View::FirstPerson);
                cam.update(body,gen::carHalfExtents(model),{},{},.016f,{},gen::carEye(model),true,viewShift(model,shift));
                CHECK(glm::distance(elbow,pose.upper*glm::vec4(bind.elbow,1))<.0001f);
                if (lean==0.f) {
                    CHECK(cam.pos.y==doctest::Approx(1.51f));
                    CHECK(cam.pos.z==doctest::Approx(-.52f));
                }
                CHECK(glm::distance(wrist,bars*glm::vec4(bind.wrist(),1))<.0001f);
            }
        }
    }
}
