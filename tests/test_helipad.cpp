#include "play.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <chrono>
#include <thread>

TEST_CASE("news helicopter: an open lobby cannot intercept F on the helipad") {
    const auto& plan=plan42();
    REQUIRE(plan.station());
    const auto& site=*plan.station();
    const auto entrance=site.door();
    Camera camera;
    Play play(plan,nullptr);
    play.spawn({entrance.x,entrance.z},std::atan2(-site.front.x,site.front.y));
    for (int i=0;i<6000 && !play.settled();++i) {
        play.update({}, {}, 1.f/60.f, camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(6));
    }
    REQUIRE(play.settled());
    const auto walk=[&](glm::vec2 m,int frames) {
        for (int i=0;i<frames;++i) play.update({.move=m},{},1.f/60.f,camera);
    };
    const auto toPad=[&]() {
        auto q=play.drawnFeet();
        return site.pad()-glm::dvec2(q.x,q.z);
    };
    walk(-site.front,12);
    walk({},10);
    REQUIRE(play.interior());
    REQUIRE(play.interior()->facility==gen::Facility::Newsroom);
    REQUIRE_FALSE(play.toggleInterior());
    REQUIRE(play.toggleCar());
    walk({},45);
    REQUIRE(std::abs(play.drawnFeet().y-site.roof())<.08);
    CHECK_FALSE(play.insideBuilding());
    for (int i=0;i<190 && glm::length(toPad())>2.8;++i) walk(glm::normalize(toPad()),1);
    walk({},42);
    REQUIRE(glm::length(toPad())<3.);
    REQUIRE_FALSE(play.atLift());
    REQUIRE_FALSE(play.insideBuilding());
    REQUIRE_FALSE(play.toggleInterior());
    REQUIRE(play.toggleCar());
    REQUIRE(play.flying());
    CHECK(play.plane()->craft()==gen::Craft::Heli);
    walk({},12);
    CHECK_FALSE(play.interior());
    REQUIRE(play.toggleCar());
    walk({},30);
    REQUIRE_FALSE(play.toggleInterior());
    REQUIRE(play.toggleCar());
    CHECK(play.flying());
}
