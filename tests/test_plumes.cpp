#include "camera.hpp"
#include "fx/volume.hpp"
#include "gen/cell.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include "rocket_cars.hpp"

#include <doctest.h>
#include <chrono>
#include <future>
#include <thread>

TEST_CASE("plumes: remote blasts keep one event apiece and independently fade after detonation" * doctest::test_suite("full")) {
    Play play(plan42(),nullptr);
    const glm::dvec3 near(32.,6.,18.), far(654123.712,489.,-120557.185);
    play.reportBlast(near,false);
    play.reportBlast(far,true);
    REQUIRE(play.detonations().size()==2);
    CHECK_FALSE(play.detonations().front().heavy);
    CHECK(play.detonations().back().heavy);
    CHECK(play.detonations().back().at==far);
    REQUIRE(play.blasts().size()==2);
    CHECK(play.blasts()[1]==far);
    CHECK(play.particles().empty());
    CHECK(play.fires().takeUpdates().empty());
    const auto fresh=play.smokeSources();
    REQUIRE(fresh.size()==2);
    CHECK(fresh.front().strength>0.f);
    CHECK(fresh.back().strength>3.f);
    CHECK(fresh.back().at==far);
    play.stageFire(20.,near);
    const auto aged=play.smokeSources();
    REQUIRE(aged.size()==2);
    CHECK(aged.front().age==doctest::Approx(20.f));
    CHECK(aged.front().strength==fresh.front().strength);
    CHECK(aged.front().opacity<fresh.front().opacity);
    CHECK(aged.back().opacity<fresh.back().opacity);
    play.stageFire(20.,near);
    REQUIRE(play.smokeSources().size()==1);
    CHECK(play.smokeSources().front().at==far);
    play.stageFire(70.,near);
    CHECK(play.smokeSources().empty());
    CHECK(play.detonations().size()==2);
}

TEST_CASE("plumes: the smoke list outlives cell unload and bypasses the nearby particle limit" * doctest::test_suite("full")) {
    const grid::CellCoord cell{-818,1120};
    const auto origin=grid::cellOrigin(cell);
    Play play(plan42(),nullptr);
    auto& fires=play.fires();
    fires.summer=false;
    gen::Placement home;
    home.type=gen::BuildingType::Victorian;
    home.seed=42;
    home.lot={{-25,-24},{25,24}};
    home.footprint=gen::footprintOf(home.model());
    home.centre={40,81};
    home.base=12;
    home.footing=11;
    const glm::dvec3 hit(origin.x+40,13,origin.y+81);
    fires.light(home,cell,hit);
    fires.load(cell,{});
    for (int i=0;i<60;++i)
        fires.light({cell,{{120,5,float(i)*3},.3f,3,2,11}});
    fires.unload(cell);
    play.stageFire(65.,{});
    const auto columns=play.smokeSources();
    REQUIRE(columns.size()==61);
    CHECK(columns.front().at==hit);
    CHECK(columns.front().age==doctest::Approx(65.f));
    CHECK(columns.back().age==doctest::Approx(65.f));
    CHECK(columns.front().strength>=2.f);
    CHECK(columns.back().strength==doctest::Approx(.6));
    CHECK(columns.back().at.y>5.);
    CHECK(columns.front().at.y-columns.front().baseDrop==doctest::Approx(home.base));
    CHECK(columns.back().at.y-columns.back().baseDrop==doctest::Approx(5.));
    CHECK(play.particles().empty());
    play.stageFire(12.,{});
    REQUIRE(play.smokeSources().size()==1);
    play.stageFire(7200.,{});
    CHECK(play.smokeSources().empty());
    auto tower=home;
    tower.type=gen::BuildingType::HighRise;
    tower.seed=43;
    tower.footprint=gen::footprintOf(tower.model());
    const auto plan=gen::interiorPlan(tower,origin);
    REQUIRE(plan);
    const auto& top=plan->floors.back();
    const auto at=plan->world({top.bounds.centre().x,top.base+1.6f,top.bounds.max.y});
    fires.light(tower,cell,at,true);
    const auto elevated=play.smokeSources();
    REQUIRE(elevated.size()==1);
    CHECK(elevated.front().at.y==doctest::Approx(at.y));
    CHECK(elevated.front().baseDrop==0.f);
}

TEST_CASE("plumes: async terrain queries apply real damage without replaying a distant detonation" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto plots=gen::planCell(plan,{});
    REQUIRE_FALSE(plots.empty());
    const auto& target=plots.front();
    const auto box=gen::buildingBoxes(target).front();
    const glm::dvec2 at(box.centre.x,box.centre.z);
    const auto begin=std::chrono::steady_clock::now();
    auto job=std::async(std::launch::async,[&]{return Play::prepareBlast(plan,at);});
    Play play(plan,nullptr);
    play.reportBlast({at.x,plan.island().ground(at)+.45,at.y},true);
    const auto prepared=job.get();
    REQUIRE_FALSE(prepared.sites.empty());
    const auto ready=std::chrono::steady_clock::now();
    play.battleImpact(at,true,true,false,&prepared);
    const auto end=std::chrono::steady_clock::now();
    using Millis=std::chrono::duration<double,std::milli>;
    MESSAGE("blast preparation incl Play setup ",Millis(ready-begin).count(),
            " ms, scene application ",Millis(end-ready).count()," ms");
    const auto* damage=play.fires().state({},target.seed);
    REQUIRE(damage);
    REQUIRE(damage->steel);
    CHECK_FALSE(damage->ruined());
    CHECK(damage->stage==fire::Stage::Ignition);
    CHECK(damage->radius==0.f);
    REQUIRE(damage->breaches.size()==1);
    CHECK(damage->breaches.front().covers(damage->hit));
    CHECK(damage->extra.empty());
    CHECK(play.colliderCells()==0);
    CHECK(play.detonations().size()==1);
    CHECK(play.particles().empty());
    CHECK_FALSE(play.smokeSources().empty());
    CHECK_FALSE(play.fires().takeUpdates().empty());
    play.battleImpact(at,false,true,true,&prepared);
    REQUIRE(play.detonations().size()==2);
    CHECK_FALSE(play.detonations().back().heavy);
    CHECK_FALSE(play.particles().empty());
}

TEST_CASE("plumes: spectator time advances the fire clock before colliders arrive" * doctest::test_suite("full")) {
    Play play(plan42(),nullptr);
    Camera camera;
    camera.place({0.,55.,0.});
    play.reportBlast({5000.,100.,5000.},false);
    const auto opacity=play.smokeSources().front().opacity;
    play.debugFlight(camera,.1f);
    CHECK(play.fires().seconds()==doctest::Approx(.1));
    CHECK(play.smokeSources().front().opacity<opacity);
}

TEST_CASE("plumes: clipped screen bounds cover every visible point, even when flying through dust") {
    Camera camera;
    camera.yaw=.31f;
    camera.pitch=-.37f;
    auto projection=camera.proj(16.f/9.f);
    projection[1][1]*=-1.f;
    const auto clip=projection*camera.viewRotation();
    const fx::VolumeView view(clip,Camera::kNear,camera.far());
    const auto forward=glm::dvec3(camera.forward()),right=glm::dvec3(camera.right());
    CHECK_FALSE(view.bounds(-forward*10.,glm::dvec3(2.)));
    CHECK_FALSE(view.bounds(forward*10.+right*25.,glm::dvec3(2.)));
    CHECK_FALSE(view.bounds(forward*1e7,glm::dvec3(1.)));
    const auto distant=view.bounds(forward*1e4,glm::dvec3(10.));
    REQUIRE(distant);
    CHECK(distant->z-distant->x<.003f);
    CHECK(distant->w-distant->y<.004f);
    for (double range:{.15,3.,15.,150.}) for (double side:{0.,.9,-1.}) {
        const auto centre=range*(forward+side*right);
        const glm::dvec3 radii(6.,1.4,6.);
        const auto rect=view.bounds(centre,radii);
        REQUIRE(rect);
        for (int j=-8;j<=8;++j) for (int i=0;i<32;++i) {
            const double a=i*.196349540849,b=j*.196349540849;
            const auto p=centre+radii*glm::dvec3(std::cos(a)*std::cos(b),std::sin(b),std::sin(a)*std::cos(b));
            const auto q=clip*glm::vec4(p,1.);
            if (q.w<Camera::kNear || std::abs(q.x)>q.w || std::abs(q.y)>q.w) continue;
            CHECK(q.x/q.w>=rect->x-.00001f);
            CHECK(q.y/q.w>=rect->y-.00001f);
            CHECK(q.x/q.w<=rect->z+.00001f);
            CHECK(q.y/q.w<=rect->w+.00001f);
        }
    }
}

TEST_CASE("plumes: settling ground surges flatten while rising smoke stays round") {
    fx::Particle p;
    p.size=40.f;
    CHECK(fx::volumeHeight(p)==20.f);
    p.kind=fx::Kind::Dust;
    p.shade=2.f;
    CHECK(fx::volumeHeight(p)==doctest::Approx(9.2));
    p.age=p.life;
    CHECK(fx::volumeHeight(p)==doctest::Approx(2.1));
    p.kind=fx::Kind::Slab;
    CHECK(fx::volumeHeight(p)==0.f);
}

TEST_CASE("plumes: a flamethrower hit on passing traffic burns before one audible blast" * doctest::test_suite("full")) {
    Play play(plan42(),nullptr);
    Camera camera;
    constexpr float dt=1.f/60.f;
    const auto tick=[&]{play.update({}, {},dt,camera);};
    play.spawn({0.,30.},0.f);
    const auto& traffic=play.traffic();
    for (int i=0;i<5000 && (!play.settled() || traffic.count()<4);++i) {
        tick();
        play.populate(camera,1.77f,dt,true);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(play.settled());
    REQUIRE(traffic.count()>=4);
    int index=0;
    while (index<traffic.count() && gen::isBike(traffic.vehicle(index).spec().model)) ++index;
    REQUIRE(index<traffic.count());
    const auto id=traffic.vehicle(index).id();
    const auto from=play.travelPosition();
    const auto target=from+glm::dvec3(0,.1,-9.);
    auto& bodies=play.world().bodies();
    bodies.SetPositionAndRotation(id,phys::toJoltPos(target),JPH::Quat::sIdentity(),JPH::EActivation::Activate);
    bodies.SetLinearAndAngularVelocity(id,JPH::Vec3::sZero(),JPH::Vec3::sZero());
    camera.place(from+glm::dvec3(0,1.4,0));
    camera.lookAt(target+glm::dvec3(0,.75,0));
    play.equipFlamethrower();
    play.setAiming(true);
    const auto count=traffic.count();
    REQUIRE(play.shoot(camera));
    REQUIRE(play.lastWeapon()==weapons::Id::Flame);
    REQUIRE(traffic.count()==count-1);
    const auto loss=play.policeRecord().history().spawn;
    REQUIRE(loss>0);
    const auto black=[&] {
        std::vector<VehicleDraw> cars;
        play.vehicles(cars);
        return std::any_of(cars.begin(),cars.end(),[&](const auto& c){
            return c.burnt && glm::distance(c.origin,target)<6.;
        });
    };
    for (int i=0;i<120;++i) {
        if (i && i%10==0) {
            camera.place(from+glm::dvec3(0,1.4,0));
            camera.lookAt(target+glm::dvec3(0,.75,0));
            REQUIRE(play.shoot(camera,true));
        }
        tick();
    }
    CHECK_FALSE(black());
    CHECK(play.blasts().empty());
    CHECK_FALSE(play.smokeSources().empty());
    CHECK(play.policeRecord().history().spawn==loss);
    for (int i=120;i<416;++i) tick();
    CHECK(play.blasts().empty());
    CHECK_FALSE(black());
    for (int i=0;i<10;++i) tick();
    REQUIRE(play.blasts().size()==1);
    CHECK(glm::distance(play.blasts().front(),target)<6.);
    CHECK(black());
    CHECK(std::any_of(play.particles().begin(),play.particles().end(),[](const auto& p){
        return p.kind==fx::Kind::Fire && p.size>1.f;
    }));
    for (int i=0;i<120;++i) tick();
    CHECK(play.blasts().size()==1);
}
