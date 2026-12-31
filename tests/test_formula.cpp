#include "anim/human.hpp"
#include "gen/formula_stand.hpp"
#include "mesh_checks.hpp"
#include "people.hpp"
#include "road_surface.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include "steering_scenarios.hpp"
#include "surface_audit.hpp"

#include <chrono>
#include <thread>

namespace {
using gen::Model;
constexpr Model field[]{Model::FormulaRed,Model::FormulaGreen,Model::FormulaBlue};
using steering_test::step;
using steering_test::runway;
}

TEST_CASE("Formula liveries share an open cockpit, independent front wheels and a moving speed bar") {
    for (auto model:field) {
        CAPTURE(int(model));
        REQUIRE(gen::isCar(model));
        CHECK(gen::isFormula(model));
        CHECK(gen::openSeat(model));
        CHECK(gen::castsShadow(model));
        CHECK_FALSE(gen::isBike(model));
        CHECK_FALSE(gen::isGrass(model));
        const auto spec=gen::carSpec(model);
        CHECK(spec.model==model);
        const auto near=gen::plantMesh(model,0),far=gen::plantMesh(model,1);
        const auto car=gen::carParts(model,true,true);
        const auto wheel=gen::carWheel(model);
        // Curved shells share smooth normals. Require consistent winding
        // while allowing the tapered intakes' interpolated normals.
        mesh_checks::checkValid(near,.45f);
        mesh_checks::checkValid(far,.4f);
        mesh_checks::checkValid(car.body,.45f);
        mesh_checks::checkValid(car.steering,.8f);
        mesh_checks::checkValid(wheel);
        CHECK(near.size()>4*far.size());
        CHECK(car.doors[0].empty());
        CHECK(car.doors[1].empty());
        CHECK(near.size()==car.body.size()+car.steering.size()+4*wheel.size());
        glm::vec3 lo(1e6f),hi(-1e6f);
        for (const auto& v:near) {
            lo=glm::min(lo,v.pos);
            hi=glm::max(hi,v.pos);
        }
        CHECK(std::abs(lo.y)<.001f);
        CHECK(std::abs(hi.y-2*spec.half.y)<.01f);
        CHECK(std::abs(hi.x-lo.x-spec.width)<.01f);
        CHECK(std::abs(hi.z-lo.z-spec.length)<.01f);
        const auto eye=surface_audit::Point(gen::carEye(model));
        const auto cabin=gen::carCabin(model);
        CHECK(eye.x==0.);
        CHECK(eye.y<cabin.seat.y+cabin.headroom);
        CHECK(eye.y>gen::carSteeringFrame(model,0)[3].y+gen::steeringRim(model));
        const auto mesh=surface_audit::prepare(near);
        CHECK(surface_audit::clear(mesh,eye,{0,.2,9.}));
        for (double s:{-1.,1.}) CHECK(surface_audit::clear(mesh,eye,{s*spec.track,.726,spec.wheelbase*.5}));
    }
    const auto bar=gen::formula::bar();
    mesh_checks::checkValid(bar);
    const auto half=gen::formula::barFrame(180),full=gen::formula::barFrame(360);
    CHECK(half[3]==full[3]);
    CHECK(2.f*half[0].x==doctest::Approx(full[0].x));
}

TEST_CASE("Formula stands sit on paved civilian hangar lanes across cell boundaries") {
    std::array<int,3> counts{};
    for (double length:{1200.,2400.,4400.}) for (double side:{1.,-1.}) for (bool military:{true,false}) {
        town::Airfield a;
        a.length=length;
        a.military=military;
        a.width=length>4000. ? 60. : 35.;
        a.height=54.;
        a.along={.6,.8};
        a.side={-.8*side,.6*side};
        a.centre=glm::dvec2(4'000'000.,-3'700'000.);
        // Position a stand just off a streaming seam, with panels on both sides.
        const auto centre=grid::cellAt(a.centre.x,a.centre.y);
        a.centre+=grid::cellOrigin(centre)+glm::dvec2(.003,-.001)-gen::formula::stand(a);
        const auto site=gen::formula::stand(a);
        std::vector<gen::Plant> cars;
        for (int i=-1;i<=1;++i) for (int j=-1;j<=1;++j)
            gen::formula::park(cars,a,{centre.x+i,centre.z+j},49);
        if (military) {
            CHECK(cars.empty());
            continue;
        }
        REQUIRE(cars.size()==1);
        const auto& car=cars.front();
        CHECK(car.model==gen::formula::livery(49,a));
        CHECK(car.tint==gen::formula::paint(car.model));
        CHECK(car.pos.y==doctest::Approx(a.height+gen::kApronLift));
        CHECK(glm::dot(glm::dvec2(std::sin(car.yaw),std::cos(car.yaw)),-a.along)>.999);
        const auto h=gen::hangarOf(a);
        CHECK(a.local(site).y-h.back>5.);
        CHECK(a.local(site).y+3.<a.apronTo()+town::kPadBack-4.);
        for (double u:{-28.,0.,3.}) for (double v:{-1.8,1.8})
            CHECK(a.paved(site+u*a.along+v*a.side));
        for (int seed=0;seed<30;++seed) {
            const auto m=gen::formula::livery(seed,a);
            REQUIRE(gen::isFormula(m));
            ++counts[std::size_t(int(m)-int(field[0]))];
        }
    }
    for (auto n:counts) CHECK(n>20);
}

TEST_CASE("Formula launch, eight forward gears, sustained maximum speed and braking") {
    for (const auto model:field) {
        CAPTURE(int(model));
        phys::World world;
        runway(world);
        phys::Vehicle car(world,gen::carSpec(model),{0,.025,0},0.f);
        for (int i=0;i<60;++i) step(world,car,{});
        float launch=0.f;
        int gear=0;
        const int frames=model==field[0] ? 2700 : 180;
        for (int i=0;i<frames;++i) {
            const float previous=car.forwardSpeed()*3.6f;
            step(world,car,{.throttle=1.f});
            const float speed=car.forwardSpeed()*3.6f;
            if (previous<100.f && speed>=100.f)
                launch=(i+(100.f-previous)/(speed-previous))*phys::World::kStep;
            if (car.gear()>gear) {
                CHECK(car.gear()==gear+1);
                gear=car.gear();
            }
            if (i>=2400) CHECK(std::abs(speed-360.f)<1.5f);
        }
        MESSAGE("Formula 0-100 ",launch," s, ",car.forwardSpeed()*3.6f," km/h in gear ",gear);
        CHECK(std::abs(launch-2.7f)<.085f);
        CHECK(car.wheelsOnGround()==4);
        if (model!=field[0]) continue;
        CHECK(gear==8);
        const auto start=car.position();
        for (int i=0;i<300;++i) step(world,car,{.brake=true});
        CHECK(glm::length(car.velocity())<.2f);
        CHECK(glm::distance(start,car.position())<165.f);
        for (int i=0;i<60;++i) step(world,car,{.throttle=-1.f});
        CHECK(car.forwardSpeed()<-1.f);
    }
}

TEST_CASE("Formula launch is consistent across the triangle seams on a paved apron") {
    for (float yaw:{0.f,.1f,.5f,1.2f,1.570796f,2.22f,-.5f,-1.2f}) for (bool hold:{false,true}) {
        CAPTURE(yaw);
        CAPTURE(hold);
        phys::World world;
        gen::CellColliders floor;
        floor.cell={0,0};
        for (int i=0;i<8;++i) for (int j=0;j<8;++j) {
            const float x=float(i*16-60),z=float(j*16-60);
            floor.triangles.insert(floor.triangles.end(),{
                {x,0,z},{x,0,z+16},{x+16,0,z},{x+16,0,z},{x,0,z+16},{x+16,0,z+16}});
        }
        world.addStatic(floor);
        phys::Vehicle car(world,gen::carSpec(field[0]),{0,.025,0},yaw);
        for (int i=0;i<60;++i) step(world,car,{.handbrake=hold,.keys=true,.brake=hold});
        float launch=0.f;
        int contacts=4;
        for (int i=0;i<180 && !launch;++i) {
            const float previous=car.forwardSpeed()*3.6f;
            step(world,car,{.throttle=1.f,.keys=true});
            contacts=std::min(contacts,car.wheelsOnGround());
            const float speed=car.forwardSpeed()*3.6f;
            if (speed>=100.f) launch=(i+(100.f-previous)/(speed-previous))*phys::World::kStep;
        }
        CHECK(contacts==4);
        CHECK(std::abs(launch-2.7f)<.05f);
    }
}

TEST_CASE("Formula holds a straight line at full power over a long tessellated runway") {
    // An angled strip crosses thousands of triangle edges. On wide, flat
    // slicks a contact that hops between the tyre shoulders can steer the car.
    for (float yaw:{.1f,.5f,1.2f,2.22f,-.5f,-1.2f}) {
        CAPTURE(yaw);
        phys::World world;
        gen::CellColliders floor;
        floor.cell={0,0};
        const glm::vec2 along{std::sin(yaw),std::cos(yaw)},side{along.y,-along.x};
        const auto at=[&](float x,float z) {
            const auto v=side*x+along*z;
            const float y=z>1400.f && z<1600.f ? .04f : 0.f;
            return glm::vec3(v.x,y,v.y);
        };
        for (int i=-4;i<5;++i) for (int j=-2;j<240;++j) {
            const float x=float(i*16-4),z=float(j*16-4);
            const auto a=at(x,z),b=at(x,z+16),c=at(x+16,z),d=at(x+16,z+16);
            floor.triangles.insert(floor.triangles.end(),{a,b,c,c,b,d});
        }
        world.addStatic(floor);
        phys::Vehicle car(world,gen::carSpec(field[0]),{0,.025,0},yaw);
        for (int i=0;i<60;++i) step(world,car,{});
        float offset=0.f;
        int contacts=4;
        for (int i=0;i<2200;++i) {
            step(world,car,{.throttle=1.f,.keys=true});
            const auto pos=car.precisePosition();
            offset=std::max(offset,std::abs(glm::dot(glm::vec2(pos.x,pos.z),side)));
            contacts=std::min(contacts,car.wheelsOnGround());
        }
        CHECK(contacts==4);
        CHECK(car.steering()==0.f);
        CHECK(offset<2.5f);
        CHECK(car.forwardSpeed()*3.6f>359.f);
    }
}

TEST_CASE("Formula wings keep all four tyres loaded in long turns and rapid changes of direction") {
    for (float kph:{90.f,210.f,350.f}) for (bool keys:{true,false}) {
        phys::World world;
        runway(world);
        phys::Vehicle car(world,gen::carSpec(field[0]),{0,.025,0},0.f);
        steering_test::accelerate(world,car,kph/3.6f);
        float maxSlip=0.f,turn=0.f;
        const auto start=car.heading();
        for (int i=0;i<240;++i) {
            const float side=i<90 || (i-90)%84>=42 ? 1.f : -1.f;
            step(world,car,{.throttle=1.f,.steer=side,.keys=keys});
            const auto v=car.velocity();
            const auto slip=std::remainder(std::atan2(v.x,-v.z)-car.heading(),6.2831853f);
            maxSlip=std::max(maxSlip,std::abs(glm::degrees(slip)));
            if (i==89) turn=std::abs(glm::degrees(std::remainder(car.heading()-start,6.2831853f)));
            REQUIRE(car.wheelsOnGround()==4);
            REQUIRE(car.body(1.f)[1].y>.96f);
        }
        CAPTURE(kph); CAPTURE(keys); CAPTURE(maxSlip); CAPTURE(turn);
        CHECK(maxSlip<11.f);
        CHECK(turn>21.f);
        CHECK(car.forwardSpeed()*3.6f>kph*.85f);
    }
}

TEST_CASE("Formula grip follows the rendered pavement and leaves the infield loose") {
    const auto& plan=plan42();
    int strips=0,lanes=0,hubs=0;
    for (const auto& a:plan.airfields()) {
        const auto paved=[&](glm::dvec2 p) {
            return town::pavedForDriving(plan,{p.x,a.height+.3,p.y});
        };
        CAPTURE(a.town);
        for (auto u:{-.35,0.,.35}) CHECK(paved(a.at(u*a.length,0.)));
        CHECK(paved(a.at(15.,a.apronFrom()+15.)));
        ++strips;
        if (!a.military) {
            CHECK(paved(gen::formula::stand(a)));
            ++lanes;
        }
        if (!a.widebodyAirport()) continue;
        ++hubs;
        for (auto v:{-1000.,1300.}) CHECK(paved(a.at(town::hub::crossU,v)));
        for (const auto& r:town::hub::taxi) CHECK(paved(a.at(.5*(r.u0+r.u1),.5*(r.v0+r.v1))));
        const auto grass=a.at(169.,-95.);
        REQUIRE(a.covers(grass));
        REQUIRE_FALSE(a.paved(grass));
        CHECK_FALSE(paved(grass));
    }
    CHECK(strips>lanes);
    CHECK(lanes>hubs);
    CHECK(hubs>0);
}

TEST_CASE("Formula driver boards at the hangar, grips the yoke and leaves in the original outfit" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto airport=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](const auto& a) {
        return a.widebodyAirport();
    });
    REQUIRE(airport!=plan.airfields().end());
    People people(42);
    Play play(plan,&people);
    Camera camera;
    const auto at=gen::formula::stand(*airport);
    play.spawn(at+1.85*airport->side,0.f);
    for (int i=0;i<5000 && !play.settled();++i) {
        play.update({}, {},phys::World::kStep,camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(6));
    }
    REQUIRE(play.settled());
    const int initial=play.outfit();
    REQUIRE(play.toggleCar());
    REQUIRE(play.driving());
    const auto model=play.car()->spec().model;
    REQUIRE(model==gen::formula::livery(plan.seed(),*airport));
    CHECK(play.outfit()>=People::kRiding);
    CHECK_FALSE(play.hiddenCars().empty());
    play.setDrive({.throttle=1.f});
    for (int i=0;i<75;++i) play.update({}, {},phys::World::kStep,camera);
    REQUIRE(play.speed()>4.f);
    std::vector<glm::mat4> joints;
    glm::dvec3 feet;
    REQUIRE(play.body(feet,joints));
    const auto alpha=play.world().alpha();
    const auto frame=play.car()->visualBody(alpha);
    const auto rest=anim::humanJoints(people.look(play.outfit()).build);
    const auto local=[&](int i) {
        const auto part=glm::vec3(joints[i]*glm::vec4(rest[i],1));
        return glm::transpose(glm::mat3(frame))*(glm::vec3(feet-play.car()->precisePosition(alpha))+part);
    };
    const auto wheel=gen::carSteeringFrame(model,play.car()->steering());
    for (int i=0;i<2;++i) {
        const auto hand=local(i ? anim::bone::HandR : anim::bone::HandL);
        const auto target=glm::vec3(wheel*glm::vec4((i ? -1.f : 1.f)*gen::steeringRim(model),0,-.02f,1));
        CHECK(glm::distance(hand,target)<.07f);
    }
    {
        Play next(plan,&people);
        next.crossOcean(play,{});
        REQUIRE(next.driving());
        REQUIRE(next.outfit()==play.outfit());
        glm::dvec3 driver;
        std::vector<glm::mat4> transferred;
        REQUIRE(next.body(driver,transferred));
        const auto* raceCar=next.car();
        const auto seat=SeatFrame(*raceCar,next.world().alpha()).at(gen::carCabin(model).seat);
        CHECK(glm::distance(driver,seat)<.001);
        next.setCarView(CarCamera::View::FirstPerson);
        CHECK_FALSE(next.body(driver,transferred));
    }
    play.setCarView(CarCamera::View::FirstPerson);
    CHECK_FALSE(play.cameraInCabin());
    play.setDrive({.brake=true});
    for (int i=0;i<120;++i) play.update({}, {},phys::World::kStep,camera);
    REQUIRE(play.toggleCar());
    CHECK_FALSE(play.driving());
    CHECK(play.outfit()==initial);
    REQUIRE(play.toggleCar());
    CHECK(play.driving());
    CHECK(play.car()->spec().model==model);
}
