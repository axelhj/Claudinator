#pragma once

#include "play.hpp"

#include <string_view>

namespace police {

inline int studyLevel(std::string_view act) {
    if (act=="patrol-van" || act=="patrol-map") return 3;
    if (act=="patrol-bike" || act=="patrol-air") return 2;
    return 1;
}

inline float studySeconds(std::string_view act) {
    return act=="patrol-foot" ? 7.f : act=="patrol-map" ? 3.4f : 2.4f;
}

inline bool outOfCar(const Play& play) {
    std::vector<VehicleDraw> cars;
    play.vehicles(cars);
    return std::any_of(cars.begin(),cars.end(),[](const auto& d) {
        return d.patrol && !d.burnt && d.doors[0]>=.9f;
    });
}

inline bool studyCamera(Play& play,Camera& camera,std::string_view act) {
    if (act=="patrol-map") return true;
    const auto frame=[&](glm::dvec3 centre,glm::dvec3 side,glm::dvec3 front) {
        const auto up=glm::dvec3(0,1,0);
        auto eye=centre;
        for (const double sign:{-1.,1.}) {
            const auto view=sign*side+front;
            const auto end=centre+view;
            glm::dvec3 hit;
            JPH::BodyID body;
            const bool blocked=play.world().sweepRound(centre+.48*view,end,JPH::BodyID(),body,hit);
            const auto to=blocked ? hit-.08*view : end;
            if (glm::distance(to,centre)>glm::distance(eye,centre)) eye=to;
            if (!blocked) break;
        }
        camera.place(eye+up*.04);
        camera.lookAt(centre);
        return true;
    };
    if (act=="patrol-air") {
        std::vector<AircraftDraw> planes;
        play.planes(planes);
        for (const auto& d:planes)
            if (d.craft==gen::Craft::PoliceHeli && glm::distance(d.origin,play.travelPosition())<130.)
                return frame(d.origin+glm::dvec3(0,1.,0),glm::dvec3(d.joints[0][0])*10.,
                             glm::dvec3(d.joints[0][2])*6.+glm::dvec3(0,3.8,0));
        return false;
    }
    if (act=="patrol-foot") {
        if (!outOfCar(play)) return false;
        std::vector<int> looks;
        std::vector<glm::dvec3> feet;
        std::vector<glm::mat4> joints;
        play.walkers(looks,feet,joints);
        for (std::size_t i=0;i<looks.size();++i) if (looks[i]>=People::kOfficer) {
            const auto delta=play.travelPosition()-feet[i];
            const auto f=glm::normalize(glm::dvec3(delta.x,.01,delta.z));
            return frame(feet[i]+glm::dvec3(0,1.05,0),glm::dvec3(f.z,0,-f.x)*1.6,
                         f*2.35+glm::dvec3(0,.35,0));
        }
        return false;
    }
    std::vector<VehicleDraw> cars;
    play.vehicles(cars);
    for (const auto& d:cars) if (d.patrol) {
        const double scale=act=="patrol-van" ? 1.32 : act=="patrol-bike" ? .70 : 1.;
        return frame(d.origin+glm::dvec3(0,.35,0),glm::dvec3(d.joints[0][0])*(3.74*scale),
                     glm::dvec3(d.joints[0][2])*(2.92*scale)+glm::dvec3(0,.87,0));
    }
    return false;
}

}
