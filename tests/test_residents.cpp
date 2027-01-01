#include "play.hpp"
#include "armoury_visit.hpp"
#include "gen/shop_attendant.hpp"
#include "stream_fixture.hpp"
#include "housing_costs.hpp"
#include "housing_view.hpp"

#include <doctest.h>
#include <algorithm>
#include <set>

namespace {
const People& models() {
    static const People pool(42);
    return pool;
}

struct ResidentFrame {
    std::vector<int> variants;
    std::vector<glm::dvec3> feet;
    std::vector<glm::mat4> joints;

    explicit ResidentFrame(const Residents& residents) {
        residents.draws(variants,feet,joints);
        REQUIRE(int(variants.size())==residents.count());
        REQUIRE(feet.size()==variants.size());
        REQUIRE(joints.size()==feet.size()*models().joints());
    }
};

gen::InteriorPlan block() {
    gen::Placement building;
    building.type=gen::BuildingType::Loft;
    building.apartments=7;
    building.street=gen::StreetLevel::LeftShop;
    building.lot={{-13.f,-10.f},{13.f,10.f}};
    building.base=81.6f;
    building.seed=761;
    building.forward=glm::normalize(glm::vec2(.45f,-.79f));
    return *gen::interiorPlan(building,{154.,-785.});
}
}

TEST_CASE("preview residents are animated and keep their positions when the door opens") {
    const auto plan=block();
    phys::World world;
    Residents scene(world,&models());
    const auto occupied=gen::occupants(plan,0);
    const auto bodies=[&] { return world.system().GetNumBodies(); };
    const auto original=bodies();
    scene.show(plan,0,false);
    CHECK_FALSE(scene.active());
    CHECK(scene.level()==0);
    REQUIRE(scene.count()>=3);
    const ResidentFrame preview(scene);
    for (int i=0;i<60;++i) scene.update(1.f/60.f,{});
    const ResidentFrame moved(scene);
    int still=0,walking=0;
    for (std::size_t i=0;i<occupied.size();++i) {
        const auto d=glm::distance(preview.feet[i],moved.feet[i]);
        if (occupied[i].seated()) {
            ++still;
            CHECK(d<.0001);
            const int head=int(i)*models().joints()+anim::bone::Head;
            CHECK(preview.joints[head]!=moved.joints[head]);
        } else {
            ++walking;
            CHECK(d>.016);
        }
    }
    CHECK(still);
    CHECK(walking);
    CHECK(bodies()==original);
    scene.show(plan,0,true);
    CHECK(scene.active());
    const ResidentFrame entered(scene);
    CHECK(moved.feet==entered.feet);
    CHECK(moved.variants==entered.variants);
    CHECK(moved.joints==entered.joints);
    CHECK(bodies()==original+entered.feet.size());
    const auto a=scene.witness(entered.feet.front(),3.);
    REQUIRE(a!=0);
    CHECK(scene.witness(entered.feet.front()+glm::dvec3(500,0,500),100.)==0);
    // Glazing changes on the same level preserve the loaded residents.
    auto broken=plan;
    broken.broken.push_back({0,1,{}});
    scene.show(broken,0,true);
    CHECK(ResidentFrame(scene).feet==moved.feet);
    for (int level:{2,4,0,1,2}) {
        scene.show(plan,level,true);
        const ResidentFrame frame(scene);
        CHECK(scene.level()==level);
        CHECK(bodies()==original+frame.feet.size());
        for (auto feet:frame.feet) {
            CHECK(plan.floorAt(plan.local(feet).y)==level);
            if (level) CHECK(scene.witness(feet,3.)!=a);
        }
    }
    scene.clear();
    CHECK(bodies()==original);
    CHECK(scene.count()==0);
    CHECK(scene.witness(plan.origin,100.)==0);
}

TEST_CASE("resident colliders receive hits and witnesses remain incapacitated on re-entry") {
    const auto plan=block();
    phys::World world;
    Residents scene(world,&models());
    scene.show(plan,1,true);
    const ResidentFrame entered(scene);
    REQUIRE(entered.feet.size()>=2);
    const auto target=entered.feet.front();
    const auto before=scene.witness(target,2.);
    JPH::BodyID body;
    glm::vec3 hit;
    REQUIRE(world.castRay(glm::vec3(target)+glm::vec3(0,1,-1),{0,0,1},2.f,body,hit));
    CHECK((world.userData(body)&phys::tag::kResident)!=0);
    CHECK((world.userData(body)&phys::tag::kKind)==phys::tag::kPerson);
    const auto injury=scene.hit(body,true);
    REQUIRE(injury);
    CHECK(injury->id==before);
    CHECK(injury->at==target);
    CHECK_FALSE(injury->officer);
    CHECK_FALSE(scene.hit(body));
    for (int i=0;i<75;++i) scene.update(1.f/60.f,{});
    CHECK(ResidentFrame(scene).feet.front()==target);
    CHECK(scene.witness(target,2.)!=before);
    scene.show(plan,0,true);
    scene.show(plan,1,true);
    CHECK(scene.witness(target,2.)!=before);
    std::vector<fx::Source> flames;
    scene.fires(flames);
    REQUIRE(flames.size()==1);
    CHECK(glm::distance(flames.front().at,target)<2.);
    CHECK(flames.front().fire>0.f);
    flames.clear();
    scene.update(10.f,{});
    scene.fires(flames);
    CHECK(flames.empty());
    const auto victims=scene.blast(plan.origin,50.f);
    CHECK(victims.size()+1==entered.feet.size());
    CHECK(scene.witness(target,50.)==0);
    CHECK(world.system().GetNumBodies()==0);
}

TEST_CASE("walking neighbours yield when obstructed instead of pushing the player") {
    const auto plan=block();
    phys::World world;
    Residents scene(world,&models());
    scene.show(plan,0,true);
    const auto people=gen::occupants(plan,0);
    auto i=std::find_if(people.begin(),people.end(),[](auto& p){return !p.seated();});
    REQUIRE(i!=people.end());
    const auto index=i-people.begin();
    const auto p=i->route.front()+i->facing*.74f;
    const auto eye=plan.world({p.x,plan.door.y,p.y});
    const auto start=ResidentFrame(scene).feet[index];
    for (int k=0;k<200;++k) scene.update(1.f/60.f,eye);
    CHECK(glm::distance(start,ResidentFrame(scene).feet[index])<.01);
    for (int k=0;k<60;++k) scene.update(1.f/60.f,{});
    CHECK(glm::distance(start,ResidentFrame(scene).feet[index])>.1);
}

TEST_CASE("entry through a staffed police lobby reports an injured officer immediately" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto& sites=plan.precincts();
    const auto site=std::find_if(sites.begin(),sites.end(),[](auto& s){return s.headquarters;});
    REQUIRE(site!=sites.end());
    const auto front=site->front;
    const auto entrance=site->door()+glm::dvec3(front.x,0,front.y)*1.31;
    Play play(plan,&models());
    Camera camera;
    play.spawn({entrance.x,entrance.z},std::atan2(-front.x,front.y));
    stream_test::until([&]{
        play.update({},{},1.f/60.f,camera);
        return play.settled();
    });
    float visibility=0.f;
    const auto preview=play.lobby(entrance+glm::dvec3(0,1.56,0),.05f,visibility);
    REQUIRE(preview);
    CHECK(preview->seed==site->seed);
    CHECK(visibility>0);
    CHECK_FALSE(play.residents().active());
    const auto outside=ResidentFrame(play.residents());
    REQUIRE(play.toggleInterior());
    REQUIRE(play.interior());
    REQUIRE(play.residents().active());
    CHECK(ResidentFrame(play.residents()).feet==outside.feet);
    for (int i=0;i<45;++i) play.update({.move=glm::vec2(-front)},{},1.f/60.f,camera);
    REQUIRE(play.insideBuilding());
    const ResidentFrame entered(play.residents());
    REQUIRE_FALSE(entered.feet.empty());
    const auto desk=entered.feet.front();
    const auto variant=entered.variants.front();
    CHECK((variant==People::kOfficer || variant==People::kOfficer+1));
    camera.place(glm::dvec3(play.drawnFeet())+glm::dvec3(0,1.4,0));
    camera.lookAt(desk+glm::dvec3(0,1.19,0));
    play.setAiming(true);
    REQUIRE(play.shoot(camera));
    CHECK(play.policeRecord().wanted().level>0);
    CHECK(play.policeRecord().history().total==0);
}

TEST_CASE("a counter clerk moves between workstations and pauses for customers") {
    gen::Placement kiosk;
    kiosk.fuel=true;
    kiosk.seed=927;
    kiosk.forward={.6f,.8f};
    kiosk.footprint={{-10,-11},{10,11}};
    kiosk.centre={65,74};
    kiosk.base=125.f;
    const auto desk=gen::shopCounter(kiosk,{});
    phys::World world;
    Residents scene(world,&models());
    scene.show(desk);
    REQUIRE(scene.count()==1);
    const auto axis=glm::dvec3(.8,0,-.6);
    const auto customer=desk.centre+glm::dvec3(.6,0,.8)*2.;
    double left=1.,right=-1.;
    for (int i=0;i<720;++i) {
        scene.show(desk);
        scene.update(1.f/60.f,{});
        const ResidentFrame at(scene);
        const auto d=at.feet[0]-desk.centre;
        const double x=glm::dot(d,axis);
        left=std::min(left,x);
        right=std::max(right,x);
        CHECK(std::abs(x)<desk.halfWalk+.001);
        CHECK(glm::length(d-x*axis)<.001);
        CHECK(desk.distance(at.feet[0])==0.f);
    }
    CHECK(left<-.71);
    CHECK(right>.71);
    for (int i=0;i<75;++i) scene.update(1.f/60.f,customer);
    const auto serving=ResidentFrame(scene).feet;
    for (int i=0;i<420;++i) scene.update(1.f/60.f,customer);
    CHECK(ResidentFrame(scene).feet==serving);
    REQUIRE(scene.blast(desk.centre,2.f).size()==1u);
    for (int i=0;i<100;++i) scene.update(1.f/60.f,customer);
    const auto asleep=ResidentFrame(scene);
    scene.clear();
    scene.show(desk);
    CHECK(ResidentFrame(scene).feet==asleep.feet);
    CHECK(scene.witness(customer,12.)==0);
}

TEST_CASE("staff load in showrooms, sandwich shops and basement armouries" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto check=[&](gen::Counter desk,glm::dvec2 spawn) {
        CAPTURE(desk.seed); CAPTURE(desk.centre.x); CAPTURE(desk.centre.z);
        const auto front=glm::dvec3(desk.facing.x,0,desk.facing.y);
        const auto eye=desk.centre+front*2.6+glm::dvec3(0,1.58,0);
        Play play(plan,&models());
        Camera camera;
        play.spawn(spawn,std::atan2(-front.x,front.z));
        stream_test::until([&]{
            play.update({},{},1.f/60.f,camera);
            return play.settled();
        });
        float visibility=1.f;
        REQUIRE_FALSE(play.lobby(eye,.05f,visibility));
        CHECK(visibility==0);
        REQUIRE(play.residents().active());
        const auto staff=ResidentFrame(play.residents());
        REQUIRE(staff.feet.size()==1);
        CHECK(glm::distance(staff.feet[0],desk.centre)==doctest::Approx(desk.halfWalk));
        const auto at=staff.feet[0]+glm::dvec3(0,1.45,0);
        JPH::BodyID body;
        glm::vec3 hit;
        REQUIRE(play.world().castRay(glm::vec3(at+2.*front),-glm::vec3(front),3.f,body,hit));
        CHECK((play.world().userData(body)&phys::tag::kResident)!=0);
        CHECK_FALSE(play.lobby(eye+glm::dvec3(0,72,0),.05f,visibility));
        CHECK(play.residents().count()==0);
    };
    const auto& show=plan.showrooms().front();
    bool dealership=false;
    for (const auto& b:gen::planCell(plan,show.cell())) if (b.dealership()) {
        check(gen::shopCounter(b,grid::cellOrigin(show.cell())),show.gate());
        dealership=true;
        break;
    }
    CHECK(dealership);
    const auto field=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](const auto& a) {
        return !a.military && glm::length(a.centre)<100000.;
    });
    REQUIRE(field!=plan.airfields().end());
    const auto tower=gen::towerCentre(*field);
    check(gen::towerCounter(*field),field->at(tower.x,tower.y-5.));
    const auto shop=weapons::shop::sample(plan);
    REQUIRE(shop);
    const auto step=shop->approach();
    const auto cell=grid::cellAt(step.x,step.z);
    const auto origin=grid::cellOrigin(cell);
    bool armoury=false;
    for (const auto& b:gen::planCell(plan,cell)) {
        if (!gen::armoury::fits(b) || gen::armoury::locate(b).at!=shop->site.at) continue;
        check(gen::shopCounter(b,origin),{step.x,step.z});
        armoury=true;
        break;
    }
    CHECK(armoury);
    for (const auto& plot:plan.plots()) {
        if (plot.zone!=grid::Zone::Industrial && plot.zone!=grid::Zone::Office) continue;
        const auto site=grid::cellAt(plot.centre.x,plot.centre.y);
        for (const auto& b:gen::planCell(plan,site)) {
            if (!b.fuel || b.services) continue;
            const auto kiosk=gen::shopCounter(b,grid::cellOrigin(site));
            check(kiosk,glm::dvec2(kiosk.centre.x,kiosk.centre.z)+21.*glm::dvec2(b.forward));
            return;
        }
    }
    FAIL("No fuel kiosk");
}

TEST_CASE("interior floor changes and resident animation costs" * doctest::test_suite("benchmark")) {
    housing_test::measure(models());
}

TEST_CASE("entering an apartment from the pavement loads neighbours on each lift stop and at each separate shop entrance"
          * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto view=views::housingView({"apartment-shop",{},{}},plan);
    REQUIRE(view);
    const auto pos=glm::dvec2(view->pos.x,view->pos.z);
    const auto front=glm::normalize(pos-glm::dvec2(view->target.x,view->target.z));
    Play play(plan,&models());
    Camera camera;
    const auto arrive=[&](glm::dvec2 xz) {
        play.spawn(xz,std::atan2(-front.x,front.y));
        stream_test::until([&]{
            play.update({},{},1.f/60.f,camera);
            return play.settled();
        });
        float visibility=0.f;
        const auto room=play.lobby(glm::dvec3(play.drawnFeet())+glm::dvec3(0,1.56,0),.05f,visibility);
        REQUIRE(room);
        CHECK(visibility>0);
        CHECK_FALSE(play.residents().active());
        REQUIRE(play.residents().count()>0);
        return *room;
    };
    const auto room=arrive(pos);
    REQUIRE(room.residentialBlock);
    REQUIRE(room.shaft);
    REQUIRE(room.shopDoors.size()==2);
    const auto walk=[&](float x,float z) {
        const auto right=glm::vec2(room.front.y,-room.front.x);
        for (int i=0;i<665;++i) {
            const auto v=room.local(play.drawnFeet());
            const auto d=glm::vec2(x-v.x,z-v.z);
            if (glm::length(d)<.18f) return true;
            const auto move=(d.x*right+d.y*room.front)/std::max(.57f,glm::length(d));
            play.update({.move=move},{},1.f/60.f,camera);
        }
        return false;
    };
    for (const auto& shop:room.shopDoors) {
        const auto p=room.world(shop.at);
        CAPTURE(shop.at.x);
        CHECK(arrive(glm::dvec2(p.x,p.z)+1.35*front).seed==room.seed);
        REQUIRE(walk(shop.at.x,shop.at.z-1.6f));
        CHECK(play.insideBuilding());
        CHECK(play.residents().active());
        CHECK_FALSE(play.atLift());
        REQUIRE(walk(shop.at.x,shop.at.z+3.35f));
        CHECK_FALSE(play.interior());
        CHECK_FALSE(play.residents().active());
    }
    const auto p=room.world(room.door);
    CHECK(arrive(glm::dvec2(p.x,p.z)+1.35*front).seed==room.seed);
    const auto at=room.liftAt(0);
    REQUIRE(walk(room.door.x,at.z));
    REQUIRE(walk(at.x,at.z));
    REQUIRE(play.atLift());
    CHECK_FALSE(play.takeLift(-1));
    CHECK_FALSE(play.takeLift(int(room.floors.size())));
    for (int level=int(room.floors.size())-1;level>=0;--level) {
        CAPTURE(level);
        REQUIRE(play.takeLift(level));
        CHECK(play.residents().level()==level);
        CHECK(play.residents().active());
        CHECK(play.residents().count()==int(gen::occupants(room,level).size()));
        for (int i=0;i<24;++i) play.update({},{},1.f/60.f,camera);
        CHECK(glm::distance(room.local(play.drawnFeet()),room.liftAt(level))<.2f);
    }
    REQUIRE(walk(room.door.x,at.z));
    REQUIRE(walk(room.door.x,room.door.z+3.35f));
    CHECK_FALSE(play.interior());
}
