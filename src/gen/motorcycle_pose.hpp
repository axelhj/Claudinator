#pragma once

#include "gen/car.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace gen::bike {

// Bars, fork and unsprung parts are in bike space. Keep the wheel in
// draw space, including its original spin, hub and puncture metadata.
struct FrontPose {
    glm::mat4 bars, fork, axle, wheel;
};

inline FrontPose frontPose(Model model, const glm::mat4& body, const glm::mat4& wheel) {
    const bool low=model==Model::CruiserBike;
    const glm::vec3 head(0,1.04f,low ? .355f : .43f);
    const glm::vec3 hub(0,.335f,low ? .795f : .72f);
    const auto axis=glm::normalize(head-hub);
    const auto local=glm::transpose(glm::mat3(body));
    const auto travel=local*glm::vec3(wheel[3]-body[3])-hub;

    // The axle doesn't spin. Read its heading in the banked frame so
    // both steering locks, traffic and freewheeling tyres work alike.
    auto across=local*glm::vec3(wheel[0]);
    if (across.x<0.f) across=-across;
    const float yaw=std::atan2(-across.z,across.x);
    // Rotate around the raked stem, preserving the tyre's ground heading.
    const float angle=std::atan2(-across.z,axis.y*across.x);
    const auto turn=glm::rotate(glm::mat4(1),angle,axis);
    const auto bars=glm::translate(glm::translate(glm::mat4(1),head)*turn,-head);
    auto fork=bars, axle=bars;
    // The yoke stays fixed while the sliders follow the suspension.
    const auto stretch=glm::vec4(travel/(head.y-hub.y),0);
    fork[1]-=stretch;
    fork[3]+=head.y*stretch;
    axle[3]+=glm::vec4(travel,0);

    auto tyre=wheel;
    const auto unsteer=glm::rotate(glm::mat4(1),-yaw,glm::vec3(0,1,0));
    const auto tilted=glm::mat3(body)*glm::mat3(turn*unsteer)*local*glm::mat3(wheel);
    for (int i=0;i<3;++i) tyre[i]=glm::vec4(tilted[i],wheel[i].w);
    return {bars,fork,axle,tyre};
}

inline glm::vec3 saddle(Model model) {
    return model == Model::CruiserBike ? glm::vec3(0,.71f,-.345f) : glm::vec3(0,.844f,-.27f);
}
inline glm::vec3 eye(Model model) {
    return model == Model::CruiserBike ? glm::vec3(0,1.55f,-.055f) : glm::vec3(0,1.62f,.104f);
}

inline glm::vec3 riderHead(Model model) { return eye(model)-glm::vec3(0,.037f,.043f); }
inline glm::vec3 riderNeck(Model model) { return riderHead(model)-glm::vec3(0,.167f,.062f); }

// The trouser seat and boots stay planted. Rotate the jacket and helmet
// together from the waist, independently of the motorcycle's cornering bank.
inline glm::mat4 torsoPose(Model model,glm::vec2 shift) {
    const auto waist=saddle(model)+glm::vec3(0,.154f,0);
    auto pose=glm::translate(glm::mat4(1),waist);
    pose=glm::rotate(pose,-.46f*shift.x,glm::vec3(0,0,1));
    pose=glm::rotate(pose,.36f*shift.y,glm::vec3(1,0,0));
    return glm::translate(pose,-waist);
}

inline glm::vec3 viewShift(Model model,glm::vec2 shift) {
    // Follow part of the head travel so the grips stay in view.
    const auto eyes=eye(model);
    return .48f*(glm::vec3(torsoPose(model,shift)*glm::vec4(eyes,1))-eyes);
}

// Rise and reach forward along the horizon. Following the tank's
// pitch here would push the eye back down into the rider at high lift.
inline glm::vec3 wheelieVisor(const glm::mat4& body) {
    const float lift=glm::smoothstep(.055f,.65f,body[2].y);
    const glm::vec3 ahead(body[2].x,0,body[2].z);
    const auto offset=glm::vec3(0,.245f,0)+.105f*ahead/std::max(.18f,glm::length(ahead));
    return glm::transpose(glm::mat3(body))*(offset*lift);
}

struct Arm {
    glm::vec3 shoulder, elbow, grip;
    glm::vec3 wrist() const { return glm::mix(elbow,grip,.82f); }
};

inline Arm arm(Model model, bool cockpit, float side) {
    const bool low=model==Model::CruiserBike;
    const auto shoulder=riderNeck(model)+glm::vec3(side*.175f,-.037f,0);
    const auto elbow=cockpit ? glm::vec3(side*.358f,low ? 1.08f : .976f,-.143f)
                             : shoulder+glm::vec3(side*.147f,low ? -.186f : -.225f,.074f);
    return {shoulder,elbow,{side*.374f,low ? 1.234f : 1.05f,low ? .211f : .288f}};
}

// Rotate a sleeve to meet its new endpoints, changing length only
// along the bone so the jacket doesn't inflate when the arm bends.
inline glm::mat4 sleeve(glm::vec3 a, glm::vec3 b, glm::vec3 from, glm::vec3 to) {
    const auto axis=glm::normalize(b-a);
    const auto dir=glm::normalize(to-from);
    const auto rotation=glm::mat3_cast(glm::quat(axis,dir));
    const auto stretch=glm::length(to-from)/glm::length(b-a)-1.f;
    const auto frame=rotation+glm::outerProduct(dir,axis)*stretch;
    auto pose=glm::mat4(frame);
    pose[3]=glm::vec4(from-frame*a,1);
    return pose;
}

struct ArmPose { glm::mat4 upper, lower; };

inline ArmPose armPose(const Arm& bind, const glm::mat4& bars, bool cockpit,
                       const glm::mat4& torso=glm::mat4(1)) {
    const auto shoulder=glm::vec3(torso*glm::vec4(bind.shoulder,1));
    const auto move=shoulder-bind.shoulder;
    const auto wrist=glm::vec3(bars*glm::vec4(bind.wrist(),1));
    // The shoulder stays on the jacket. The elbow follows the hand
    // partway and swings outwards as the bars come towards the rider.
    const auto delta=wrist-bind.wrist()-move;
    auto elbow=bind.elbow+move+delta*(cockpit ? .75f : .48f);
    elbow.x+=std::copysign(.28f*std::max(0.f,-delta.z),bind.elbow.x);
    return {cockpit ? glm::mat4(1) : sleeve(bind.shoulder,bind.elbow,shoulder,elbow),
            sleeve(bind.elbow,bind.wrist(),elbow,wrist)};
}

} // namespace gen::bike
