#pragma once

#include "play.hpp"
#include "shared_plan.hpp"
#include "gen/cell.hpp"
#include "gen/car.hpp"

#include <doctest.h>
#include <algorithm>
#include <chrono>
#include <thread>

namespace rocket_cars {

struct Parked {
    JPH::BodyID id;
    gen::Model model;
    glm::dvec3 centre;
};

// Locate the actual unpromoted parking bodies loaded by Play. Stage only
// the poses, leaving ownership, ray casting and projectile travel intact.
inline std::vector<Parked> parked(Play& play) {
    std::vector<Parked> out;
    for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
        const grid::CellCoord cell{x,z};
        const auto o=grid::cellOrigin(cell);
        for (const auto& p:gen::cellColliders(plan42(),cell).cars) {
            if (gen::isBike(p.model) || gen::isCart(p.model) || p.model==gen::Model::Semi) continue;
            const auto at=glm::dvec3(o.x,0,o.y)+glm::dvec3(p.pos);
            JPH::BodyID id;
            glm::vec3 hit;
            auto& w=play.world();
            if (!w.castRay(glm::vec3(at)+glm::vec3(0,3.8f,0),{0,-1,0},4.f,id,hit)) continue;
            if ((w.userData(id)&phys::tag::kKind)!=phys::tag::kCar) continue;
            if (std::any_of(out.begin(),out.end(),[&](auto& old){return old.id==id;})) continue;
            out.push_back({id,p.model,at});
            if (out.size()==3) return out;
        }
    }
    return out;
}

TEST_CASE("RPG: direct rockets detonate parked, driven and traffic cars at contact" * doctest::test_suite("full")) {
    Play play(plan42(),nullptr);
    Camera camera;
    constexpr float dt=1.f/60.f;
    const auto tick=[&]{play.update({}, {},dt,camera);};
    bool moving=false,owned=false;
    SUBCASE("a parking row and the limits of the shock wave") {}
    SUBCASE("a traffic vehicle transfers once") {moving=true;}
    SUBCASE("a full Jolt vehicle after its driver got out") {owned=true;}
    play.spawn({0.,30.},0.f);
    if (!moving) play.setTrafficDensity(0);
    const auto& traffic=play.traffic();
    for (int i=0;i<5000 && (!play.settled() || (moving && traffic.count()<4));++i) {
        tick();
        if (moving) play.populate(camera,1.77f,dt,true);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(play.settled());
    std::vector<Parked> slots;
    JPH::BodyID direct;
    gen::Model model=gen::Model::Sedan;
    if (moving) {
        int i=0;
        while (i<traffic.count() && gen::isBike(traffic.vehicle(i).spec().model)) ++i;
        REQUIRE(i<traffic.count());
        direct=traffic.vehicle(i).id();
        model=traffic.vehicle(i).spec().model;
    } else if (owned) {
        play.seatDriver(false);
        REQUIRE(play.car());
        direct=play.car()->id();
        REQUIRE(play.toggleCar());
        for (int i=0;i<240 && !play.onFoot();++i) tick();
        REQUIRE(play.onFoot());
    } else {
        slots=parked(play);
        REQUIRE(slots.size()==3);
        direct=slots.front().id;
        model=slots.front().model;
    }
    auto& bodies=play.world().bodies();
    const auto from=play.travelPosition();
    const auto target=from+glm::dvec3(0,.1,-15.);
    const auto move=[&](JPH::BodyID id,glm::dvec3 at) {
        bodies.SetPositionAndRotation(id,phys::toJoltPos(at),JPH::Quat::sIdentity(),JPH::EActivation::Activate);
        bodies.SetLinearAndAngularVelocity(id,JPH::Vec3::sZero(),JPH::Vec3::sZero());
    };
    move(direct,target);
    const auto near=target+glm::dvec3(4.5,0,0),far=target+glm::dvec3(-13.,0,0);
    if (!slots.empty()) {
        move(slots[1].id,near);
        move(slots[2].id,far);
    }
    camera.place(from+glm::dvec3(0,1.4,0));
    camera.lookAt(target+glm::dvec3(0,.75,0));
    glm::vec3 initial;
    JPH::BodyID body;
    REQUIRE(play.world().castRay(camera.pos,camera.forward(),18.f,body,initial));
    REQUIRE(body==direct);
    play.equipRocketLauncher();
    play.setAiming(true);
    REQUIRE(play.shoot(camera));
    REQUIRE(play.lastWeapon()==weapons::Id::Rocket);
    REQUIRE(play.detonations().empty());
    for (int i=0;i<45 && play.detonations().empty();++i) tick();
    REQUIRE(play.detonations().size()==1);
    const auto blast=play.detonations().front();
    CHECK_FALSE(blast.heavy);
    CHECK(glm::distance(blast.at,target)<4.);
    CHECK_FALSE(play.smokeSources().empty());
    const auto flash=std::count_if(play.particles().begin(),play.particles().end(),[](const auto& p) {
        return p.kind==fx::Kind::Fire && p.size>1.f;
    });
    CHECK(flash>20);
    const auto wrecks=[&] {
        std::vector<VehicleDraw> draws;
        play.vehicles(draws);
        std::erase_if(draws,[](const auto& d){return !d.burnt;});
        return draws;
    };
    auto burnt=wrecks();
    REQUIRE_FALSE(burnt.empty());
    const auto car=std::find_if(burnt.begin(),burnt.end(),[&](const auto& d){
        return d.model==model && glm::distance(d.origin,target)<4.;
    });
    REQUIRE(car!=burnt.end());
    CHECK(car->burnAge>=0.f);
    CHECK(car->burnAge<.1f);
    if (moving) for (int i=0;i<traffic.count();++i) CHECK_FALSE(traffic.vehicle(i).id()==direct);
    const auto loss=play.policeRecord().history().spawn;
    CHECK(loss>0);
    for (int i=0;i<90;++i) tick();
    CHECK(play.detonations().size()==1);
    CHECK(play.policeRecord().history().spawn==loss);
    if (!slots.empty()) {
        CHECK(std::find(play.hiddenCars().begin(),play.hiddenCars().end(),slots.front().centre)!=play.hiddenCars().end());
        for (int i=0;i<360;++i) tick();
        const auto later=wrecks();
        CHECK(std::any_of(later.begin(),later.end(),[&](const auto& d){
            return d.model==slots[1].model && glm::distance(d.origin,near)<10. && d.burnAge<1.f;
        }));
        CHECK(std::none_of(later.begin(),later.end(),[&](const auto& d){return glm::distance(d.origin,far)<5.;}));
        CHECK(play.detonations().size()>=2);
    }
}

}
