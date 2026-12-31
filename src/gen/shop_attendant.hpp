#pragma once

#include "gen/armoury.hpp"
#include "gen/sandwich.hpp"
#include "rng.hpp"

namespace gen {

// These interiors are already part of the street mesh. Place the staff
// behind their counters, without replacing the shop with a floor shell.
struct Counter {
    std::uint64_t seed;
    glm::dvec3 centre;
    glm::vec2 facing;
    float halfWalk;
    Footprint room;

    float distance(glm::dvec3 eye) const {
        const auto d=eye-centre;
        if (d.y<-.3 || d.y>3.74) return 1.e6f;
        const auto delta=glm::vec2(d.x,d.z);
        const auto u=glm::vec2(facing.y,-facing.x);
        const auto at=glm::vec2(glm::dot(delta,u),glm::dot(delta,facing));
        return glm::distance(at,glm::clamp(at,room.min,room.max));
    }
};

inline Counter shopCounter(const Placement& b,glm::dvec2 origin) {
    const auto key=rng::hash(b.seed,0xC141,int(origin.x+b.centre.x),int(origin.y+b.centre.y));
    const auto at=[&](glm::vec3 p) {
        const auto d=b.centre+glm::vec2(b.forward.y,-b.forward.x)*p.x+b.forward*p.z;
        return glm::dvec3(origin.x+d.x,b.base+p.y,origin.y+d.y);
    };
    if (b.dealership()) {
        const auto base=b.footprint.min.y;
        const auto z=base+1.247f;
        return {key,at({0,0,z}),b.forward,1.48f,
                {{b.footprint.min.x,base-z},{b.footprint.max.x,b.footprint.max.y-z}}};
    }
    if (b.fuel) {
        const auto p=sandwichCounter(b)+glm::vec3(0,.04f,-.66f);
        return {key,at(p),b.forward,.74f,{{-6.1f,-.33f},{2.5f,6.23f}}};
    }
    const auto site=armoury::locate(b);
    return {key,site.world({0,.028f,4.163f},origin),-b.forward,1.86f,
            {{armoury::left,4.163f-armoury::depth},{armoury::right,4.163f}}};
}

inline Counter towerCounter(const town::Airfield& airfield) {
    const auto tower=towerCentre(airfield);
    const auto z=towerDesk+.817f;
    const auto p=airfield.at(tower.x,tower.y+z);
    const auto key=rng::hash(0xCA5E,int(p.x),int(p.y));
    return {key,{p.x,airfield.height+.048,p.y},-glm::vec2(airfield.side),.74f,
            {{-3.f,z-3.f},{3.f,z+3.f}}};
}

}
