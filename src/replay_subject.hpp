#pragma once

#include "play.hpp"
#include "replay_follow.hpp"

namespace replay {

inline Subject subjectOf(const Play& play) {
    Subject s;
    s.at=play.travelPosition();
    const auto heading=[&](float yaw) { s.forward={std::sin(yaw),0.f,-std::cos(yaw)}; };
    heading(play.yaw());
    s.inside=play.insideBuilding();
    if (play.flying()) {
        const auto& plane=*play.plane();
        s.mode=plane.heli() ? Mode::Helicopter : Mode::Plane;
        s.forward=plane.forward();
        s.size=2.*std::max(plane.spec().wingHalf.x,plane.spec().hullHalf.z);
    } else if (play.driving()) {
        const auto& car=*play.car();
        s.mode=gen::isBike(car.spec().model) ? Mode::Bike : Mode::Car;
        heading(car.heading());
        s.size=2.*car.spec().half.z;
    } else if (play.boating()) {
        const auto& boat=*play.boat();
        s.mode=Mode::Boat;
        s.forward=boat.forward();
        s.size=gen::boatSize(boat.kind()).length;
    } else if (play.riding()) {
        const auto& rail=play.trains();
        const auto lead=rail.car(rail.trains().at(std::size_t(play.riddenTrain())),0);
        s.mode=Mode::Train;
        s.at=lead.pos;
        s.forward=lead.rot[2];
    } else if (play.swimming()) s.mode=Mode::Swim;
    else if (play.descent().active())
        s.mode=play.descent().fill>.1f ? Mode::Canopy : Mode::Fall;
    return s;
}

}
