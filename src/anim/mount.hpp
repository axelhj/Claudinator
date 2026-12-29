#pragma once

#include "anim/human.hpp"
#include "gen/motorcycle_pose.hpp"

#include <glm/gtc/quaternion.hpp>

namespace anim::mount {

// Character bind space faces -Z. Work in bike space (+Z forward,
// +X to the rider's left), then apply the vehicle frame once.
inline std::vector<glm::mat4> nodes(gen::Model model,const Build& build,float phase,
                                    float shove=0.f,float steer=0.f) {
    using namespace bone;
    using glm::vec3;
    const auto rest=humanJoints(build);
    const auto seat=gen::bike::saddle(model);
    const bool low=model==gen::Model::CruiserBike;
    const auto ease=[&](float a,float b){ return glm::smoothstep(a,b,phase); };
    const float up=std::sin(glm::pi<float>()*ease(.08f,.94f));
    const float settle=ease(.53f,1.f);
    const float across=ease(.23f,.84f);
    const float lean=.40f*up+(low ? .14f : .45f)*ease(.04f,.64f);
    const auto origin=vec3(.64f,0,seat.z);
    const auto hips=glm::mix(origin+rest[Hips],seat+vec3(0,.103f,0),settle)
        +vec3(.64f*(settle-across),.09f*up,.04f*up);
    const auto id=glm::mat4(1);
    const auto face=glm::rotate(id,glm::pi<float>(),vec3(0,1,0));
    const auto jacket=glm::rotate(id,lean,vec3(1,0,0))*face;
    const auto move=[&](vec3 at,const glm::mat4& rot) { return glm::translate(id,at)*rot; };
    std::vector<glm::mat4> joints(Count);
    const auto spine=[&](int i){ return hips+glm::mat3(jacket)*(rest[i]-rest[Hips]); };
    joints[Root]=move(hips-rest[Hips],face);
    joints[Hips]=move(hips,face);
    for (int i:{Spine,Chest,Neck,ShoulderL,ShoulderR}) joints[i]=move(spine(i),jacket);
    const auto head=spine(Neck)+glm::mat3(face)*(rest[Head]-rest[Neck]);
    joints[Head]=move(head,face);
    joints[Jaw]=move(head+glm::mat3(face)*(rest[Jaw]-rest[Head]),face);
    // Keep elbows and knees on the outside as the hands close on the
    // bars and the planted boot pushes up to clear the passenger seat.
    const auto limb=[&](int i,vec3 start,vec3 target,vec3 pole,glm::mat4 end) {
        const float a=glm::distance(rest[i],rest[i+1]),b=glm::distance(rest[i+1],rest[i+2]);
        const float len=std::max(.01f,glm::distance(target,start));
        const auto axis=(target-start)/len;
        const float along=std::clamp(.5f*(len+(a*a-b*b)/len),.05f,a);
        const auto normal=glm::normalize(pole-axis*glm::dot(pole,axis));
        const auto mid=start+axis*along+normal*std::sqrt(std::max(.0001f,a*a-along*along));
        const auto point=[&](int n,vec3 p,vec3 q) {
            const auto v=glm::mat3(face)*(rest[n+1]-rest[n]);
            const auto turn=glm::quat(glm::normalize(v),glm::normalize(q-p));
            joints[n]=move(p,glm::mat4_cast(turn)*face);
        };
        point(i,start,mid);
        point(i+1,mid,target);
        joints[i+2]=move(target,end);
    };
    const auto stem=vec3(0,1.04f,low ? .355f : .43f);
    const auto bars=glm::mat3(glm::rotate(id,-steer*.48f,glm::normalize(vec3(0,1,-.44f))));
    for (float side:{1.f,-1.f}) {
        const int arm=side>0 ? UpperArmL : UpperArmR, leg=side>0 ? UpperLegL : UpperLegR;
        const auto shoulder=spine(arm);
        const auto grip=stem+bars*(gen::bike::arm(model,false,side).grip-stem);
        const float grasp=(side>0 ? ease(0,.36f) : ease(.15f,.64f))*(1.f-shove);
        const auto hang=shoulder+glm::mat3(face)*(rest[arm+2]-rest[arm]);
        const auto wrist=glm::mix(hang,grip+vec3(0,.028f,-.076f),grasp)
                        +vec3(0,.13f*std::sin(glm::pi<float>()*grasp),0);
        limb(arm,shoulder,wrist,{side*.46f,-.9f,-1},glm::rotate(id,-1.45f*grasp,vec3(1,0,0))*face);
        const auto hip=hips+glm::mat3(face)*(rest[leg]-rest[Hips]);
        const auto peg=vec3(side*.264f,.447f,low ? -.167f : -.232f);
        const auto foot=origin+glm::mat3(face)*rest[leg+2];
        const float step=side>0 ? ease(.67f,1.f) : ease(.14f,.80f);
        auto ankle=glm::mix(foot,peg,step);
        if (side<0) {
            const float swing=std::sin(glm::pi<float>()*step);
            ankle+=vec3(-.14f*step,.87f,-.51f)*swing;
        } else ankle.x-=.33f*ease(.31f,.70f)*(1.f-step);
        limb(leg,hip,ankle,{side*(.06f+.56f*across),.02f,1.f},face);
    }
    if (shove>0.f) {
        const auto shift=vec3(-1.06f*shove,.21f*std::sin(glm::pi<float>()*shove)-.11f*shove,0);
        const auto tip=glm::rotate(glm::translate(id,hips+shift),.88f*shove,vec3(0,0,1));
        const auto transform=glm::translate(tip,-hips);
        for (auto& m:joints) m=transform*m;
    }
    return joints;
}

inline void draw(const Rig& rig,const Build& build,gen::Model model,const glm::mat4& bike,
                 float phase,float shove,float steer,std::vector<glm::mat4>& out) {
    const auto pose=nodes(model,build,phase,shove,steer);
    const glm::mat4 frame{glm::mat3(bike)};
    for (const auto& j:rig.joints) out.push_back(frame*pose[j.node]*j.inverseBind);
    out.emplace_back(0.f);
}

} // namespace anim::mount
