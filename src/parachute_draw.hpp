#pragma once
#include "anim/air_water_pose.hpp"
#include "parachute.hpp"
#include "weapons.hpp"

inline anim::AirWaterPose descentPose(const phys::Descent& d,glm::vec3 velocity) {
    const float forward=glm::length(glm::vec2(velocity.x,velocity.z));
    const float pitch=std::atan2(forward,std::max(1.f,-velocity.y));
    return {false,d.elapsed,0,d.tumble(),d.harness(),d.steer,pitch,std::max(0.f,-d.trim),
            d.tuck(),d.canopyDive()};
}

void drawParachute(std::vector<weapons::Draw>& items,const phys::Descent& d,const anim::AirWaterAnchors& body,
                   glm::dvec3 feet,bool firstPerson);
