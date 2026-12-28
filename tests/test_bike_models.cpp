#include "gen/motorcycle.hpp"
#include "cars.hpp"
#include "renderer_parked.hpp"
#include "mesh_checks.hpp"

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
