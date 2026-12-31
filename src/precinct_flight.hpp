#pragma once

#include "plan.hpp"
#include "vehicle_draw.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace town {

template<class Available>
void parkedPatrols(const Plan& plan,glm::dvec3 eye,std::vector<AircraftDraw>& out,Available available) {
    for (const auto& site:plan.precincts()) {
        if (!site.headquarters || glm::distance(eye,site.pad(0))>4000.) continue;
        const auto yaw=float(std::atan2(site.front.x,site.front.y));
        for (int i=0;i<2;++i) {
            if (!available(site,i)) continue;
            auto& helicopter=out.emplace_back();
            helicopter.craft=gen::Craft::PoliceHeli;
            helicopter.origin=site.pad(i);
            helicopter.joints.fill(glm::rotate(glm::mat4(1),yaw,glm::vec3(0,1,0)));
        }
    }
}

}
