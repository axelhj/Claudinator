#pragma once

#include "boarding.hpp"
#include "follow_camera.hpp"

namespace boarding {

// The rider changes direction twice around a parked bike. Keep the yaw
// under mouse control and frame both subjects, easing toward chase height
// during the leg swing. The saddle is never a substitute for foot height.
inline void followBike(FollowCamera& view,const Person& rider,const glm::mat4& bike,
                       float height,float range,glm::vec2 look,float dt,const FollowCamera::Cast& cast) {
    const float mount=rider.act==anim::Act::GetIn ? glm::smoothstep(0.f,1.f,rider.phase) : 0.f;
    const auto offset=glm::vec3(rider.at.x,0.f,rider.at.z);
    const float share=.36f*(1.f-glm::smoothstep(1.7f,4.2f,glm::length(offset)));
    const auto target=glm::vec3(bike[3])+glm::mat3(bike)*offset*((1.f-share)*(1.f-mount));
    view.height=glm::mix(FollowCamera::kFocusHeight,height,mount);
    view.range=glm::mix(FollowCamera::kDistance,range,mount);
    view.maxPitch=FollowCamera::kMaxPitch*(1.f-mount);
    view.still=0.f;
    view.update(target,{},view.yaw,look,dt,cast);
}
}
