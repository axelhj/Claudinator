#include "play.hpp"
#include "stream_fixture.hpp"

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
