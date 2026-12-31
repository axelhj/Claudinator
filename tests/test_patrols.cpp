#include "play.hpp"
#include "gen/cell.hpp"
#include "police/valuation.hpp"
#include "stream_fixture.hpp"
#include "vehicle_test.hpp"
#include "police/garage.hpp"
#include "police/approach.hpp"

#include <doctest.h>
#include <algorithm>

namespace {

struct Street {
    static const People* people() {
        static const People pool(42);
        return &pool;
    }

    Play play{plan42(),people()};
    Camera camera;
    void step() { play.update({},{},1.f/60.f,camera); }
    Street() {
        if (!play.spawnStarter()) play.spawn({0.,30.},1.f);
        stream_test::until([&] { step(); return play.settled(); });
    }
    void call(int level) {
        play.stagePatrol(level);
        REQUIRE(play.policeRecord().wanted().level==level);
        for (int i=0;i<600 && !play.pursued();++i) step();
        REQUIRE(play.pursued());
        REQUIRE_FALSE(play.policeBlips().empty());
        REQUIRE(play.patrolCount()<=police::groundLimit(level)+police::airLimit(level));
    }
};

}

TEST_CASE("police: street patrols have real drivers, stop, dismount and subdue" * doctest::test_suite("full")) {
    Street scene;
    auto& p=scene.play;
    scene.call(1);
    std::vector<VehicleDraw> cars;
    p.vehicles(cars);
    const auto car=std::find_if(cars.begin(),cars.end(),[](auto& d){return d.patrol;});
    REQUIRE(car!=cars.end());
    CHECK(car->model==gen::Model::Sedan);
    CHECK(car->flash>=0);
    std::vector<int> looks;
    std::vector<glm::dvec3> feet;
    std::vector<glm::mat4> joints;
    p.walkers(looks,feet,joints);
    CHECK(looks.size()==feet.size());
    CHECK(std::count_if(looks.begin(),looks.end(),[](int i){return i==People::kOfficer || i==People::kOfficer+1;})==1);
    CHECK(p.policeRecord().history().pending.empty());
    CHECK(p.policeRecord().history().total==0);
    for (int i=0;i<1800 && p.health()==1.f;++i) scene.step();
    CHECK(p.health()<1.f);
    p.hurtPlayer(1.f);
    scene.step();
    CHECK_FALSE(p.pursued());
    CHECK(p.policeBlips().empty());
    CHECK(p.policeRecord().wanted().level==0);
}

TEST_CASE("police: escalation deploys motorcycles, vans and airborne helicopters" * doctest::test_suite("full")) {
    Street scene;
    auto& p=scene.play;
    for (int level:{2,3}) {
        scene.call(level);
        for (int i=0;i<170;++i) scene.step();
        std::vector<AircraftDraw> planes;
        p.planes(planes);
        CHECK(std::count_if(planes.begin(),planes.end(),[&](const auto& d) {
            return d.craft==gen::Craft::PoliceHeli && glm::distance(d.origin,p.travelPosition())<120.;
        })==police::airLimit(level));
        std::vector<VehicleDraw> cars;
        p.vehicles(cars);
        CHECK(std::any_of(cars.begin(),cars.end(),[&](const auto& d) {
            return d.patrol && d.model==(level==2 ? gen::Model::CruiserBike : gen::Model::Van);
        }));
        CHECK(p.patrolCount()<=police::groundLimit(level)+police::airLimit(level));
    }
}

TEST_CASE("police: arriving cruisers turn from either street lane into a narrow garage") {
    for (double width:{7.,9.,14.,21.}) for (double side:{-1.,1.}) {
        const police::Garage bay{{0,0},{0,1},{side,0},width,3.3};
        for (double s=-12.;s<=bay.turnLength()+width;s+=.2)
            REQUIRE(bay.station(bay.point(s))==doctest::Approx(s).epsilon(.0001));
        phys::World w;
        vehicle_test::floor(w);
        const auto start=bay.point(-18.);
        const auto spec=gen::carSpec(gen::Model::Sedan);
        phys::Vehicle cruiser(w,spec,{start.x,.08,start.y},float(side*1.570796327));
        const auto point=[&] {
            auto p=cruiser.precisePosition();
            return glm::dvec2(p.x,p.z);
        };
        double widest=0.;
        for (int tick=0;tick<900;++tick) {
            const auto body=cruiser.body(1);
            const glm::dvec2 forward=glm::normalize(glm::dvec2(body[2].x,body[2].z));
            const auto p=point();
            for (double end:{-1.,1.}) {
                const auto edge=bay.local(p+end*spec.half.z*forward);
                if (edge.y<.1) widest=std::max(widest,std::abs(edge.x)+spec.half.x);
            }
            cruiser.drive(bay.guide(p,forward,cruiser.forwardSpeed(),spec.wheelbase,true),phys::World::kStep);
            w.step();
            cruiser.afterStep();
        }
        CAPTURE(width); CAPTURE(side); CAPTURE(widest); CAPTURE(point().x); CAPTURE(point().y);
        CHECK(bay.parked(point()));
        CHECK(widest<town::Precinct::laneWidth*.5f-.1f);
        CHECK(std::abs(cruiser.forwardSpeed())<.2f);
    }
}

TEST_CASE("police: garage departures join the traffic lane facing forward") {
    for (double width:{7.,9.,14.,21.}) for (double side:{-1.,1.}) {
        const police::Garage bay{{0,0},{0,1},{side,0},width,3.8};
        phys::World w;
        vehicle_test::floor(w);
        const auto spec=gen::carSpec(gen::Model::Sedan);
        phys::Vehicle cruiser(w,spec,{0,.08,-bay.depth},0.f);
        double widest=0.;
        bool entered=false;
        for (int tick=0;tick<800;++tick) {
            const auto body=cruiser.body(1);
            const glm::dvec2 forward=glm::normalize(glm::dvec2(body[2].x,body[2].z));
            auto pos=cruiser.precisePosition();
            const glm::dvec2 at(pos.x,pos.z);
            for (double end:{-1.,1.}) {
                const auto edge=bay.local(at+end*spec.half.z*forward);
                if (edge.y<.1) widest=std::max(widest,std::abs(edge.x)+spec.half.x);
            }
            if (bay.cleared(at)) {
                CAPTURE(width); CAPTURE(side); CAPTURE(pos.z);
                CHECK(glm::dot(forward,bay.along)<-.91);
                CHECK(std::abs(pos.z-width)<1.25);
                entered=true;
                break;
            }
            cruiser.drive(bay.guide(at,forward,cruiser.forwardSpeed(),spec.wheelbase,false),phys::World::kStep);
            w.step();
            cruiser.afterStep();
        }
        CAPTURE(width); CAPTURE(side); CAPTURE(widest);
        CHECK(entered);
        CHECK(widest<town::Precinct::laneWidth*.5f-.1f);
    }
}

TEST_CASE("police: hitting a parked station helicopter is billed and reported immediately" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    auto site=std::find_if(plan.precincts().begin(),plan.precincts().end(),[](const auto& s) {
        return s.headquarters;
    });
    REQUIRE(site!=plan.precincts().end());
    Play p(plan,Street::people());
    Camera camera;
    const auto target=site->pad(0);
    const auto side=site->right();
    const auto pad=glm::dvec2(target.x,target.z);
    p.spawn(pad+side*3.3,0.f);
    auto step=[&] { p.update({},{},1.f/60.f,camera); };
    stream_test::until([&] { step(); return p.settled(); });
    REQUIRE(std::abs(p.travelPosition().y-target.y)<.5);
    REQUIRE(p.patrolParked(*site,0));
    REQUIRE(p.patrolParked(*site,1));
    camera.place(p.travelPosition()+glm::dvec3(0,1.4,0));
    camera.lookAt(target+glm::dvec3(0,1.4,0));
    p.setAiming(true);
    REQUIRE(p.shoot(camera));
    auto& record=p.policeRecord();
    REQUIRE(record.wanted().level==1);
    CHECK(record.history().total>0);
    CHECK(record.history().total==record.history().spawn);
    CHECK(record.history().total<police::aircraftPrice(gen::Craft::PoliceHeli));
    CHECK(record.history().active.front().centre==plan.frame().toWorld(pad));
    CHECK(p.patrolParked(*site,0));
    for (int i=0;i<600 && !p.patrolCount();++i) step();
    CHECK(p.patrolCount()==1);
    const auto total=record.history().total;
    p.hurtPlayer(1.f);
    CHECK(!p.pursued());
    CHECK(record.history().total==total);
    CHECK(record.history().spawn==0);
}

TEST_CASE("police: unassisted street response after a witnessed signal" * doctest::test_suite("benchmark")) {
    Street scene;
    auto& p=scene.play;
    auto& camera=scene.camera;
    p.allowFlareIgnition(false);
    p.selectWeapon(1);
    p.setAiming(true);
    camera.pitch=1.48f;
    REQUIRE(p.shoot(camera));
    p.setAiming(false);
    const auto& record=p.policeRecord();
    REQUIRE_FALSE(record.history().pending.empty());
    const auto start=record.history().clock;
    const auto elapsed=[&] { return record.history().clock-start; };
    double ambient=-1,report=-1,sight=-1,injury=-1;
    int peak=0;
    for (int i=0;i<30*300 && !p.deaths();++i) {
        p.update({},{},1.f/30.f,camera);
        peak=std::max(peak,p.patrolCount());
        if (p.patrolCount() && ambient<0.) ambient=elapsed();
        if (record.wanted().level && report<0.) report=elapsed();
        if (p.pursued() && sight<0.) sight=elapsed();
        if (p.health()<1 && injury<0.) injury=elapsed();
    }
    MESSAGE("Seconds to local patrol ",ambient,", report ",report,", sighting ",sight,
            ", first damage ",injury,", subdued ",p.deaths() ? elapsed() : -1.,", max patrols ",peak);
    CHECK(ambient>0.);
    CHECK(report>=180.);
    CHECK(report<180.1);
    CHECK(sight>=report);
    CHECK(peak<=3);
}

TEST_CASE("police: officers round the nearer end of a parked car without crossing the body") {
    for (double angle:{0.,.72,1.92}) for (double side:{1.,-1.}) for (double end:{-1.,1.}) {
        const police::Obstruction car{{520000.,-680000.},{std::sin(angle),std::cos(angle)},{1.25,2.52}};
        auto pos=car.world({1.6*side,-.38});
        const auto goal=car.world({-10.*side,6.*end});
        for (int tick=0;tick<600 && glm::distance(pos,goal)>.02;++tick) {
            const auto next=car.next(pos,goal);
            REQUIRE_FALSE(car.crosses(car.local(pos),car.local(next)));
            const auto d=glm::distance(pos,next);
            REQUIRE(d>.001);
            pos+=std::min(.06/d,1.)*(next-pos);
        }
        CHECK(glm::distance(pos,goal)<.02);
        const auto sameSide=car.world({5.*side,8.*end});
        const auto start=car.world({2.*side,0.});
        CHECK(car.next(start,sameSide)==sameSide);
    }
}

TEST_CASE("police: a dispatched cruiser leaves a generated underground garage" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto& list=plan.precincts();
    auto site=std::find_if(list.begin(),list.end(),[](const auto& s) { return s.underground; });
    REQUIRE(site!=list.end());
    const auto mouth=site->garage();
    const auto entry=glm::dvec2(mouth.x,mouth.z);
    const auto at=entry+site->front*3.2-site->right()*4.;
    Play p(plan,Street::people());
    p.setTrafficDensity(0);
    Camera camera;
    p.spawn(at,0.f);
    auto step=[&] { p.update({},{},1.f/60.f,camera); };
    stream_test::until([&] { step(); return p.settled(); });
    p.stagePatrol(1);
    std::vector<VehicleDraw> cars;
    double initial=0.,best=-100.;
    for (int tick=0;tick<1200 && best<1.;++tick) {
        step();
        cars.clear();
        p.vehicles(cars);
        auto car=std::find_if(cars.begin(),cars.end(),[](const auto& d){ return d.patrol; });
        REQUIRE(car!=cars.end());
        const auto v=car->origin-mouth;
        const auto depth=glm::dot(site->front,glm::dvec2(v.x,v.z));
        const auto offset=glm::dot(site->right(),glm::dvec2(v.x,v.z));
        if (!tick) {
            CAPTURE(depth); CAPTURE(offset); CAPTURE(v.y);
            initial=depth;
            REQUIRE(initial<-10.);
            REQUIRE(std::abs(offset)<.25);
            REQUIRE(v.y< -1.7);
        }
        best=std::max(best,depth);
    }
    CAPTURE(initial); CAPTURE(best);
    CHECK(best>=1.);
}

TEST_CASE("police: a dismounted officer runs back to the same cruiser when the player gets away" * doctest::test_suite("full")) {
    Street scene;
    auto& p=scene.play;
    scene.call(1);
    auto siren=[&] { return p.pursuitSounds()[0]; };
    for (int i=0;i<60*20 && siren().gain>.5f;++i) scene.step();
    const auto stopped=siren();
    REQUIRE(stopped.gain>0.f);
    REQUIRE(stopped.gain<.5f);
    const auto before=p.travelPosition();
    for (int i=0;i<45;++i) scene.step();
    REQUIRE(p.pursued());
    float yaw=0.f;
    const auto away=Play::onSidewalk(plan42(),{before.x+85.,before.z+25.},yaw);
    REQUIRE(glm::distance(away,glm::dvec2(stopped.at.x,stopped.at.z))>55.);
    p.teleport(away,scene.camera);
    stream_test::until([&] { scene.step(); return p.settled(); });
    for (int i=0;i<60*10 && siren().gain<.5f;++i) scene.step();
    REQUIRE(p.pursued());
    CHECK(siren().id==stopped.id);
    CHECK(siren().gain>.5f);
    double moved=0.;
    for (int i=0;i<300 && moved<2.;++i) {
        scene.step();
        moved=glm::distance(stopped.at,siren().at);
    }
    CAPTURE(moved);
    CHECK(moved>=2.);
    CHECK(siren().id==stopped.id);
    CHECK(p.policeRecord().history().spawn==0);
}

TEST_CASE("police: a fatal bomb includes the property loss in the lifetime total" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto plots=gen::planCell(plan,{});
    REQUIRE_FALSE(plots.empty());
    const auto& plot=plots.front();
    const auto box=gen::buildingBoxes(plot).front();
    Play play(plan,nullptr);
    Camera camera;
    play.spawn({box.centre.x,box.centre.z},0.f);
    stream_test::until([&] { play.update({},{},1.f/60.f,camera); return play.settled(); });
    play.bombBurst(play.travelPosition(),{0,-1,0});
    REQUIRE(play.health()==0.f);
    const auto* damage=play.fires().state({},plot.seed);
    const auto district=plan.metro().district(glm::dvec2(plot.centre));
    const auto loss=police::Property::at(plot,district).cost(damage);
    REQUIRE(loss>0);
    const auto& record=play.policeRecord();
    CHECK(record.history().total>=loss);
    CHECK(record.history().spawn==0);
    CHECK(record.history().pending.empty());
    CHECK(record.wanted().level==0);
}
