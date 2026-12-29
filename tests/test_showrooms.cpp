#include "gen/showroom.hpp"
#include "gen/sandwich.hpp"
#include "gen/cell.hpp"
#include "gen/car.hpp"
#include "map_places.hpp"
#include "mesh_checks.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include <doctest.h>
#include <chrono>
#include <thread>
namespace {
using M=gen::Model;
using Shop=town::Showroom;
gen::Placement placement(const town::ShowroomSite& site) {
    for (const auto& b:gen::planCell(plan42(),site.cell())) if (b.dealership()) return b;
    FAIL("No building at the showroom marker");
    return {};
}

constexpr float dt=phys::World::kStep;
void visit(Play& play, Camera& camera, const town::ShowroomSite& shop) {
    const glm::vec2 f(shop.front);
    play.spawn(shop.gate(),std::atan2(-f.x,f.y));
    for (int i=0;i<6000 && !play.settled();++i) {
        play.update({}, {}, dt, camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    REQUIRE(play.settled());
}

void walk(Play& play,Camera& camera,glm::vec2 dir,float length) {
    const auto from=play.drawnFeet();
    for (int i=0;i<360;++i) {
        play.update({.move=dir,.walk=true},{},dt,camera);
        const auto d=play.drawnFeet()-from;
        if (glm::dot(dir,glm::vec2(d.x,d.z))>length) break;
    }
    for (int i=0;i<12;++i) play.update({},{},dt,camera);
}

void driveOut(Play& play, Camera& camera,const town::ShowroomSite& shop) {
    play.setDrive({.throttle=.6f});
    double distance=-10.;
    int breaks=0;
    for (int i=0;i<240 && play.driving();++i) {
        play.update({}, {},dt,camera);
        for (const auto& hit : play.takeGlassBreaks()) {
            ++breaks;
            CHECK(std::abs(glm::dot(glm::dvec2(hit.x,hit.z)-shop.door(),shop.front))<.25);
            const glm::dvec2 along(shop.front.y,-shop.front.x);
            double lo=1e6,hi=-1e6;
            int shards=0;
            for (const auto& shard : play.particles()) {
                if (shard.kind!=fx::Kind::Glass) continue;
                const auto d=shard.pos-hit;
                const auto u=glm::dot(glm::dvec2(d.x,d.z),along);
                lo=std::min(lo,u);
                hi=std::max(hi,u);
                ++shards;
            }
            CHECK(shards>200);
            CHECK(hi-lo>6.);
        }
        if (!play.driving()) break;
        const auto q=play.car()->precisePosition();
        distance=glm::dot(glm::dvec2(q.x,q.z)-shop.door(),shop.front);
        if (distance>4.) break;
    }
    CHECK(breaks==1);
    CHECK(distance>4.);
    CHECK_FALSE(play.insideBuilding());
}

bool has(const auto& vehicles,M model) {
    return std::any_of(vehicles.begin(),vehicles.end(),[&](const auto& v){ return v.model==model; });
}
}

TEST_CASE("showrooms: civilian airport frequency, city locations and four inventories") {
    const auto& plan=plan42();
    const town::MapPlaces places(plan);
    REQUIRE(places.showrooms>=4);
    CHECK(places.showrooms>=places.airports.size()*.8);
    CHECK(places.showrooms<=places.airports.size()*1.2);
    int urban=0;
    for (const auto& site:plan.showrooms()) {
        CHECK(plan.showroomIn(site.cell())==&site);
        CHECK(town::closestShowroom(plan,site.gate(),1500.)==&site);
        if (plan.metro().tile(town::layoutAt(site.plot))) ++urban;
    }
    CHECK(urban>int(places.showrooms/2));
    std::array<bool,5> seen{};
    for (const auto& site:plan.showrooms()) {
        if (seen[int(site.kind)]) continue;
        seen[int(site.kind)]=true;
        const auto p=placement(site);
        CHECK(p.showroom==site.kind);
        const auto door=grid::cellOrigin(site.cell())+glm::dvec2(p.centre+p.forward*p.footprint.max.y);
        CHECK(glm::distance(door,site.door())<.001);
        std::vector<gen::Plant> cars;
        gen::displayVehicles(cars,p);
        CHECK(cars.size()==4);
        const auto physics=gen::cellColliders(plan,site.cell());
        for (const auto& car:cars) {
            CHECK(std::any_of(physics.cars.begin(),physics.cars.end(),[&](const auto& v) {
                return v.model==car.model && v.pos==car.pos && v.tint==car.tint;
            }));
        }
        if (site.kind==Shop::Motorcycles) {
            CHECK(has(cars,M::SuperBike));
            for (const auto& v:cars) CHECK(gen::isBike(v.model));
        }
        if (site.kind==Shop::Performance) {
            CHECK(has(cars,M::Saetta));
            CHECK(has(cars,M::SaettaSport));
            CHECK(gen::carSpec(M::SaettaSport).mass<gen::carSpec(M::Saetta).mass);
            CHECK(gen::carMesh(M::SaettaSport,0).size()>gen::carMesh(M::Saetta,0).size());
            CHECK(has(cars,M::Coupe));
            CHECK(has(cars,M::CoupeShort));
        }
        if (site.kind==Shop::Classics) for (const auto& v:cars) CHECK(v.model==M::Roadster);
        if (site.kind==Shop::Combined) {
            CHECK(has(cars,M::SuperBike));
            CHECK(has(cars,M::Saetta));
            CHECK(has(cars,M::Roadster));
        }
    }
    CHECK(std::count(seen.begin(),seen.end(),true)==4);
}

TEST_CASE("showrooms: every marker resolves to a stocked level floor" * doctest::test_suite("full")) {
    for (const auto& site:plan42().showrooms()) {
        CAPTURE(site.plot.x); CAPTURE(site.plot.y);
        const auto p=placement(site);
        CHECK(p.showroom==site.kind);
        const auto door=grid::cellOrigin(site.cell())+glm::dvec2(p.centre+p.forward*p.footprint.max.y);
        CHECK(glm::distance(door,site.door())<.001);
        CHECK(p.base-p.apron<.47f);
        std::vector<gen::Plant> cars;
        gen::displayVehicles(cars,p);
        CHECK(cars.size()==4);
        for (const auto& v:cars) {
            const auto position=grid::cellOrigin(site.cell())+glm::dvec2(v.pos.x,v.pos.z);
            CHECK(v.pos.y==doctest::Approx(p.base+.015f));
            CHECK(plan42().island().ground(position)<v.pos.y);
        }
    }
}

TEST_CASE("showrooms: the vintage two-seater has an open cockpit and a separate windscreen") {
    const auto v=gen::carMesh(M::Roadster,0);
    const auto eye=gen::carEye(M::Roadster);
    int screen=0;
    for (const auto& x:v) {
        if (x.material==unsigned(Material::CarGlass)) {
            ++screen;
            CHECK(x.pos.z>eye.z);
        }
        if (x.pos.z<.15f && x.pos.z>-.85f) CHECK(x.pos.y<1.24f);
    }
    CHECK(screen>=24);
    const auto parts=gen::carParts(M::Roadster,true,true);
    CHECK_FALSE(parts.doors[0].empty());
    CHECK_FALSE(parts.doors[1].empty());
    CHECK_FALSE(parts.steering.empty());
}

TEST_CASE("showrooms: a shot from the street opens one pane and riding out breaks the other") {
    const auto& plan=plan42();
    REQUIRE_FALSE(plan.showrooms().empty());
    const auto& shop=plan.showrooms().front();
    REQUIRE(shop.kind==Shop::Combined);
    const auto b=placement(shop);
    const glm::vec2 f(shop.front),right(f.y,-f.x);
    Play play(plan,nullptr);
    Camera camera;
    visit(play,camera,shop);
    const auto glass=[&](int side) {
        const auto at=shop.gate()+double(side)*5.5*glm::dvec2(right);
        const glm::vec3 eye(at.x,shop.base+1.6f,at.y);
        const glm::vec3 into(-f.x,0,-f.y);
        JPH::BodyID id;
        glm::vec3 point;
        return play.world().castRay(eye,into,4.f,id,point);
    };
    REQUIRE(glass(1));
    REQUIRE(glass(-1));
    const auto at=shop.door()+5.5*glm::dvec2(right)-shop.front;
    camera.place(glm::dvec3(play.drawnFeet())+glm::dvec3(0,1.6,0));
    camera.lookAt({at.x,shop.base+1.6f,at.y});
    play.setAiming(true);
    REQUIRE(play.shoot(camera));
    play.setAiming(false);
    CHECK(play.takeGlassBreaks().size()==1);
    CHECK(play.takeGlassBreaks().empty());
    CHECK_FALSE(glass(1));
    CHECK(glass(-1));
    walk(play,camera,-f,7.7f);
    REQUIRE(play.insideBuilding());
    walk(play,camera,-right,1.15f);
    CHECK_FALSE(play.toggleInterior());
    REQUIRE(play.toggleCar());
    REQUIRE(play.boarding());
    double step=0.;
    for (int i=0;i<480 && play.boarding();++i) {
        const auto eye=camera.precisePosition();
        play.update({},{},dt,camera);
        step=std::max(step,glm::distance(eye,camera.precisePosition()));
    }
    MESSAGE("Showroom camera peak step ",step," m"); CHECK(step<.24);
    REQUIRE(play.driving()); REQUIRE(play.car()->spec().model==M::SuperBike);
    CHECK(play.outfit()==People::kJacket);
    driveOut(play,camera,shop);
    REQUIRE(play.fires().changes(shop.cell()));
    CHECK(play.fires().changes(shop.cell())->showroomGlass==3);
    const auto changes=play.fires().takeUpdates();
    REQUIRE_FALSE(changes.empty());
    for (int lod:{0,1,2}) {
        for (const bool broken:{false,true}) {
            std::vector<Vertex> mesh;
            MeshBuilder builder(mesh);
            gen::drawShowroom(builder,b,lod,broken ? play.fires().changes(shop.cell()) : nullptr);
            gen::showroomRamp(builder,b);
            mesh_checks::checkValid(mesh);
            const auto glass=std::count_if(mesh.begin(),mesh.end(),[](auto& v) {
                return v.material==unsigned(Material::CarGlass);
            });
            CHECK(glass==(broken ? 0 : 24));
        }
    }
}

TEST_CASE("showrooms: drive a roadster or track coupe out through its own window" * doctest::test_suite("full")) {
    for (auto kind:{Shop::Classics,Shop::Performance}) {
        CAPTURE(int(kind));
        const auto& sites=plan42().showrooms();
        const auto it=std::find_if(sites.begin(),sites.end(),[&](const auto& site){return site.kind==kind;});
        REQUIRE(it!=sites.end());
        const glm::vec2 f(it->front),right(f.y,-f.x);
        Play play(plan42(),nullptr);
        Camera camera;
        visit(play,camera,*it);
        walk(play,camera,-f,4.52f);
        REQUIRE(play.insideBuilding());
        walk(play,camera,right,6.12f);
        REQUIRE_FALSE(play.toggleInterior());
        REQUIRE(play.toggleCar());
        for (int i=0;i<650 && play.boarding();++i) play.update({},{},dt,camera);
        REQUIRE(play.driving());
        REQUIRE(play.car()->spec().model==(kind==Shop::Classics ? M::Roadster : M::SaettaSport));
        play.setCarView(CarCamera::View::FirstPerson);
        CHECK(play.cameraInCabin()==(kind==Shop::Performance));
        driveOut(play,camera,*it);
        REQUIRE(play.fires().changes(it->cell()));
        CHECK(play.fires().changes(it->cell())->showroomGlass==2);
    }
}

TEST_CASE("station counters use the kiosk opening at both regular and motorway sites") {
    for (bool motorway : {false,true}) {
        gen::Placement station;
        station.services=motorway;
        station.fuel=true;
        station.footprint.max={10,11};
        station.base=14.f;
        station.forward={.6f,.8f};
        station.centre={20,20};
        const auto stand=gen::sandwichCounter(station);
        const glm::dvec2 origin(500,1000);
        const auto near=[&](float x,float z,float y) {
            const auto at=origin+glm::dvec2(station.centre+station.forward*(stand.z+z)+glm::vec2(.8f,-.6f)*(stand.x+x));
            return gen::inShop(station,origin,{at.x,station.base+y,at.y});
        };
        CHECK(near(0,.9f,.05f));
        CHECK_FALSE(near(0,.9f,4.1f));
        CHECK_FALSE(near(0,-1.f,0));
        CHECK_FALSE(near(3,.9f,0));
        station.fuel=false;
        CHECK_FALSE(near(0,.9f,.05f));
    }
}

TEST_CASE("walking to a fuel kiosk buys repeat sandwiches up to full health") {
    const auto& plan=plan42();
    for (const auto& plot : plan.plots()) {
        if (plot.zone!=grid::Zone::Industrial && plot.zone!=grid::Zone::Office) continue;
        const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
        for (const auto& p : gen::planCell(plan,cell)) {
            if (!p.fuel || p.services) continue;
            const auto f=p.forward;
            const auto stand=gen::sandwichCounter(p);
            const auto start=grid::cellOrigin(cell)+glm::dvec2(p.centre+glm::vec2(f.y,-f.x)*stand.x+f*(stand.z+20.f));
            Play play(plan,nullptr);
            Camera camera;
            play.spawn(start,std::atan2(-f.x,f.y));
            for (int i=0;i<6000 && !play.settled();++i) {
                play.update({}, {}, dt, camera);
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
            }
            REQUIRE(play.settled());
            play.hurtPlayer(.8f);
            CHECK_FALSE(play.buySandwich());
            for (int i=0;i<380 && !play.inSandwichShop(true);++i) play.update({.move=-f},{},dt,camera);
            REQUIRE(play.inSandwichShop(true));
            CHECK(play.insideBuilding());
            CHECK(play.firstPerson());
            CHECK(play.buySandwich());
            CHECK(play.health()==doctest::Approx(.7f));
            CHECK(play.buySandwich());
            CHECK(play.health()==1.f);
            CHECK_FALSE(play.buySandwich());
            play.hurtPlayer(1.f);
            CHECK_FALSE(play.buySandwich());
            CHECK(play.health()==0.f);
            return;
        }
    }
    FAIL("No fuel station generated");
}

TEST_CASE("walk into the airport tower and buy a sandwich inside") {
    const auto& plan=plan42();
    const auto field=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](const auto& a) {
        return !a.military && glm::length(a.centre)<100000.;
    });
    REQUIRE(field!=plan.airfields().end());
    const auto tower=gen::towerCentre(*field);
    const glm::vec2 f(field->side);
    Play play(plan,nullptr);
    Camera camera;
    play.spawn(field->at(tower.x,tower.y-5.),std::atan2(f.x,-f.y));
    for (int i=0;i<6000 && !play.settled();++i) {
        play.update({}, {}, dt, camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    REQUIRE(play.settled());
    play.hurtPlayer(.25f);
    CHECK_FALSE(play.buySandwich());
    walk(play,camera,f,5.3f);
    REQUIRE(play.inSandwichShop(true));
    CHECK(play.firstPerson());
    CHECK(play.buySandwich());
    CHECK(play.health()==1.f);
    walk(play,camera,-f,5.f);
    CHECK_FALSE(play.inSandwichShop());
}

TEST_CASE("a bike left inside an office lobby can be mounted and dismounted with F") {
    const auto& plan=plan42();
    const auto& shop=plan.showrooms().front();
    const glm::vec2 f(shop.front);
    Play play(plan,nullptr);
    Camera camera;
    visit(play,camera,shop);
    walk(play,camera,-f,7.7f);
    walk(play,camera,{-f.y,f.x},1.15f);
    REQUIRE(play.toggleCar());
    REQUIRE(play.boarding());
    for (int i=0;i<480 && play.boarding();++i) play.update({},{},dt,camera);
    REQUIRE(play.driving());
    REQUIRE(gen::isBike(play.car()->spec().model));
    const auto bike=play.car()->id();
    std::optional<gen::InteriorPlan> office;
    for (int x : {-1,0}) for (int z : {-1,0}) {
        for (const auto& b:gen::planCell(plan,{x,z})) {
            if (b.type!=gen::BuildingType::Office) continue;
            auto p=gen::interiorPlan(b,grid::cellOrigin({x,z}));
            if (p && (!office || glm::length(p->origin)<glm::length(office->origin))) office=std::move(p);
        }
    }
    REQUIRE(office);
    auto point=[&](float x,float z) { return office->world(office->door+glm::vec3(x,.13f,z)); };
    const auto gate=point(0,4);
    play.teleport({gate.x,gate.z},camera);
    for (int i=0;i<6000 && !play.settled();++i) {
        play.update({}, {},dt,camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    REQUIRE(play.driving());
    const auto yaw=std::atan2(office->front.x,office->front.y);
    // Park beside the door, then put the bike inside the open shell.
    play.world().relocate(bike,point(-1.1f,1.3f),yaw,{});
    for (int i=0;i<4;++i) play.update({},{},dt,camera);
    REQUIRE(play.toggleCar());
    CHECK(play.outfit()==People::kJacket);
    REQUIRE(play.toggleInterior());
    REQUIRE(play.interior());
    play.world().relocate(bike,point(-1.1f,-2.5f),yaw,{});
    walk(play,camera,-office->front,3.8f);
    REQUIRE(play.insideBuilding());
    for (int i=0;i<3;++i) {
        REQUIRE_FALSE(play.toggleInterior());
        REQUIRE(play.toggleCar());
        for (int step=0;step<480 && play.boarding();++step) play.update({},{},dt,camera);
        CHECK(play.driving()==(i!=1));
        if (play.driving()) CHECK(play.car()->id()==bike);
    }
}
