#pragma once

#include "play.hpp"

#include <string_view>

namespace police {

inline const town::Precinct* nearestHQ(const town::Plan& plan) {
    const town::Precinct* best=nullptr;
    for (const auto& site:plan.precincts()) if (site.headquarters &&
        (!best || glm::distance(site.centre,plan.startCentre())<glm::distance(best->centre,plan.startCentre())))
        best=&site;
    return best;
}

inline int studyLevel(std::string_view act) {
    if (act=="patrol-van" || act=="patrol-map") return 3;
    if (act=="patrol-bike" || act=="patrol-air") return 2;
    return 1;
}

inline float studySeconds(std::string_view act) {
    return act=="patrol-foot" ? .5f : act=="patrol-map" ? 3.4f : 2.4f;
}

inline bool outOfCar(const Play& play) {
    std::vector<VehicleDraw> cars;
    play.vehicles(cars);
    return std::any_of(cars.begin(),cars.end(),[](const auto& d) {
        return d.patrol && !d.burnt && d.doors[0]>=.9f;
    });
}

// Wait for the nose of a departing car to clear the lintel before
// framing it from across the driveway. The ramp length varies by site.
inline bool leavingGarage(const Play& play,const town::Plan& plan,Camera* camera=nullptr) {
    std::vector<VehicleDraw> cars;
    play.vehicles(cars);
    for (const auto& site:plan.precincts()) {
        const auto entrance=site.garage();
        if (glm::distance(entrance,play.travelPosition())>12.) continue;
        for (const auto& d:cars) if (d.patrol) {
            const auto v=d.origin-entrance;
            const auto depth=glm::dot(site.front,glm::dvec2(v.x,v.z));
            if (depth<1.6) continue;
            if (camera) {
                camera->place(site.at(site.half.x+5.25,1.47,site.half.y+6.35));
                camera->lookAt(entrance+glm::dvec3(0,1.47,0));
            }
            return true;
        }
    }
    return false;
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
        std::vector<VehicleDraw> cars;
        play.vehicles(cars);
        auto car=std::find_if(cars.begin(),cars.end(),[](const auto& d) {
            return d.patrol && !d.burnt && d.doors[0]>=.9f;
        });
        if (car==cars.end()) return false;
        std::vector<int> looks;
        std::vector<glm::dvec3> feet;
        std::vector<glm::mat4> joints;
        play.walkers(looks,feet,joints);
        for (std::size_t i=0;i<looks.size();++i) if (looks[i]>=People::kOfficer) {
            if (glm::distance(feet[i],car->origin)>4.) continue;
            const auto side=glm::dvec3(car->joints[0][0]);
            const auto along=glm::dvec3(car->joints[0][2]);
            return frame(feet[i]+glm::dvec3(0,1.05,0)-side*.58,-along*2.35,
                         side*3.1+glm::dvec3(0,.31,0));
        }
        return false;
    }
    std::vector<VehicleDraw> cars;
    play.vehicles(cars);
    for (const auto& d:cars) if (d.patrol) {
        if (act=="patrol-bike")
            return frame(d.origin+glm::dvec3(0,.70,0),glm::dvec3(d.joints[0][0])*2.8,
                         glm::dvec3(d.joints[0][2])*1.15+glm::dvec3(0,.11,0));
        const double scale=act=="patrol-van" ? 1.32 : 1.;
        return frame(d.origin+glm::dvec3(0,.35,0),glm::dvec3(d.joints[0][0])*(3.74*scale),
                     glm::dvec3(d.joints[0][2])*(2.92*scale)+glm::dvec3(0,.87,0));
    }
    return false;
}

}
