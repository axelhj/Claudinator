#pragma once

#include "anim/mount.hpp"
#include "people.hpp"
#include "study_capture.hpp"

// Exercise the same outfit meshes, bike-space joints and pose sampling as Play.
namespace vehicle_lab {
template<class View>
bool characters(StudyCapture& lab,std::uint64_t seed,VehicleDraw bike,glm::vec3 centre,const View& view) {
    People people(seed);
    lab.renderer.initCharacters(people.rigs(),people.close(),{},people.joints());
    bike.rider=false;
    const glm::vec3 street(-3.3f,0,-5);
    bike.origin=centre+street;
    const auto actor=[&](std::string name,int id,glm::vec3 eye,glm::vec3 target,float fov,
                         bool seated,float phase=0,float shove=0,const char* clip="Idle") {
        std::vector<glm::mat4> joints;
        const auto& rig=people.rig(id);
        if (seated) anim::mount::draw(rig,people.look(id).build,bike.model,bike.joints[0],phase,shove,0,joints);
        else {
            auto pose=anim::restPose(rig);
            const auto& motion=rig.clips[rig.clip(clip)];
            anim::sample(motion,phase*motion.duration,true,pose);
            anim::skinMatrices(rig,anim::globals(rig,pose),glm::mat4(1),joints);
            joints.emplace_back(0.f);
        }
        const auto camera=view(street+eye,street+target,fov);
        const auto at=camera.precisePosition();
        std::vector<VehicleDraw> vehicles;
        if (seated) vehicles.push_back(bike);
        lab.renderer.setVehicles(vehicles,{},{},{},{},{},at);
        lab.renderer.setCharacters({id},{bike.origin},joints,at);
        return lab.capture(camera,name,lab.now);
    };
    for (int i=0;i<5;++i) {
        if (!actor("mount-"+std::to_string(i),People::kJacket,{2.9f,1.56f,-2.36f},{.16f,.97f,-.14f},37,true,.25f*i)) return false;
    }
    for (int i=0;i<3;++i)
        if (!actor("unseat-"+std::to_string(i),People::rider(1),{-2.15f,1.37f,3.8f},{-.42f,.96f,0},33,true,1,.48f*i)) return false;
    for (int id:{People::kJacket,People::kLeather,People::kPilot})
        if (!actor(id==People::kPilot ? "flightsuit" : id==People::kLeather ? "leather" : "jacket",
                   id,{1.14f,1.23f,-3.15f},{0,.95f,0},37,false)) return false;
    for (int id:{0,1,2,3,5,7,9,10}) {
        const float h=people.look(id).build.height;
        if (!actor("face-"+std::to_string(id),id,{.31f,h*.955f,-.88f},{0,h*.918f,0},27,false)) return false;
    }
    for (const char* clip:{"Walking","Running"}) for (int i=0;i<8;++i)
        if (!actor(std::string(clip)+"-"+std::to_string(i),0,{3.7f,1.25f,-1.47f},{0,.96f,-.05f},33,false,
                   i/8.f,0,clip)) return false;
    return true;
}
}
