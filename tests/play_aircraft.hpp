#pragma once

#include "play.hpp"
#include <doctest.h>

// The news helicopter now carries a parachute. With no manual pull,
// impact speed determines injury when the pilot reaches the water.
inline void checkWaterBailout(Play& play,Camera& camera,const town::Plan& plan,double height) {
    const double x=plan.bounds().half().x+100.;
    REQUIRE(plan.island().ground({x,0.})<0.);
    play.world().bodies().SetPosition(play.plane()->id(),JPH::RVec3(x,height,0.),JPH::EActivation::Activate);
    play.update({}, {}, 1.f/30.f,camera);
    REQUIRE(play.toggleCar());
    REQUIRE(play.descent().active());
    for (int i=0;i<480 && play.descent().active();++i) play.update({}, {}, 1.f/60.f,camera);
    CHECK_FALSE(play.descent().active());
    if (height>20.) CHECK(play.deaths()==1);
    else {
        CHECK(play.swimming());
        CHECK(play.health()>0.f);
        CHECK(play.health()<1.f);
        CHECK(play.deaths()==0);
    }
}
