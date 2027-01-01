#pragma once

#include "gen/ruins.hpp"
#include "vehicle_stage.hpp"

namespace vehicle_lab {

// Follow the same two meshes across sun, rain, night and four days of
// cooling. The upload is deliberately outside the loop.
inline bool burnStudy(SDL_Window* window,const std::string& path,const char* shaders) {
    StudyCapture lab;
    if (!lab.init(window,path,shaders)) return false;
    constexpr double ignition=7303.5;
    fire::Cell cell;
    cell.charTree({{-3.35f,0,0},.305f,2.38f},ignition);
    cell.charTree({{-4.93f,0,-1.23f},.155f,3.98f},ignition);
    std::vector<Vertex> mesh;
    gen::Instances trees;
    gen::burntTrees(mesh,trees,cell,0);
    platform(lab,std::move(mesh));

    VehicleDraw d;
    d.model=gen::Model::Sedan;
    d.origin=centre;
    d.burnt=true;
    d.paint={.09f,.24f,.68f};
    d.joints.fill(glm::mat4(1));
    const auto car=gen::carSpec(d.model);
    for (int i=1;i<=4;++i) {
        d.joints[i][3]={(i%2 ? 1.f : -1.f)*car.track,car.wheelR,(i<=2 ? .5f : -.5f)*car.wheelbase,1};
        if (!(i%2)) d.joints[i]=glm::rotate(d.joints[i],3.14159265f,glm::vec3(0,1,0));
    }
    const auto frame=[&](const std::string& name,double age,double time,bool wet=false) {
        auto light=dayclock::at(time);
        if (wet) light.weather={0,1,1,0};
        else light.sunshine=1.f;
        lab.renderer.setDaylight(light);
        lab.renderer.setParticles({},ignition+age);
        d.burnAge=float(age);
        lab.renderer.setVehicles({d},{},{},{},{},{},centre);
        const bool far=name=="far";
        const glm::vec3 aim(-3.35f,2.f,0),offset(1.75f,1.45f,1.79f);
        const auto stem=view(aim+offset*(far ? 40.f : 1.f),aim,far ? 1.04f : 40.f);
        return lab.capture(view({4.3f,2.77f,4.92f},{0,.73f,0},33),"wreck-"+name,lab.now+1.) &&
               lab.capture(stem,"stem-"+name,lab.now+1.);
    };
    if (!frame("fresh",8,dayclock::kMidday) || !frame("night",8,dayclock::kMidnight) || !frame("damp",8,dayclock::kMidday,true) ||
        !frame("cool",85,dayclock::kMidday) || !frame("four-min",240,dayclock::kMidday) || !frame("seven-min",420,dayclock::kMidday) ||
        !frame("black",480,dayclock::kMidday) || !frame("ash",dayclock::kCycle,dayclock::kMidday) ||
        !frame("fading",2*dayclock::kCycle,dayclock::kMidday) || !frame("cold",4*dayclock::kCycle,dayclock::kMidday)) return false;

    // Frame both instance meshes at a comparable apparent size.
    for (int lod=1;lod<=2;++lod) {
        gen::Instances plants;
        std::vector<Vertex> ground;
        gen::burntTrees(ground,plants,cell,lod);
        for (auto& i:plants.data) i.pos+=centre;
        for (auto& g:plants.groups) { g.lo+=centre; g.hi+=centre; }
        MeshBuilder m(ground);
        m.surface={Material::Concrete,{.58f,.61f,.63f}};
        m.box(centre-glm::vec3(0,.085f,0),{105,.085f,105},kTop);
        lab.renderer.uploadCell({0,0},lod,pack::indexedCell(ground),std::move(plants),false,false,true);
        if (!frame(lod==1 ? "mid" : "far",8,dayclock::kMidday)) return false;
    }
    return true;
}
}
