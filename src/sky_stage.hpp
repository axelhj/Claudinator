#pragma once
#include "vehicle_stage.hpp"
#include "gen/plants.hpp"

namespace vehicle_lab {

// Repeatable sky and light study with a fixed treeline and matched clear,
// city and overcast night frames. --garage-stage <dir> --view sky
inline bool skyStudy(SDL_Window* window, const std::string& path, const char* shaders) {
    StudyCapture lab;
    if (!lab.init(window,path,shaders)) return false;
    std::vector<Vertex> trees;
    const auto a=gen::plantMesh(gen::Model::PineA,1);
    const auto b=gen::plantMesh(gen::Model::PineB,1);
    for (int i=0;i<232;++i) {
        const float angle=2.4f*i, radius=36.f+(i*31)%52;
        const float gap=std::abs(std::cos(angle)*dayclock::kWest.x+std::sin(angle)*dayclock::kWest.z);
        const float scale=(.65f+.072f*((i*59)%10))*(1.f-.61f*glm::smoothstep(.945f,.99f,gap));
        glm::vec3 base(radius*std::cos(angle),-.2f,radius*std::sin(angle));
        for (auto v:(i%2 ? a : b)) {
            // The side cards in this fixed camera study always face the eye.
            const auto face=[&](glm::vec3 p) {
                return glm::vec3(-p.x*std::sin(angle)-p.z*std::cos(angle),p.y,
                                 p.x*std::cos(angle)-p.z*std::sin(angle));
            };
            v.pos=base+face(v.pos)*scale;
            v.normal=face(v.normal);
            trees.push_back(v);
        }
    }
    MeshBuilder ground(trees);
    ground.surface={Material::Ground,{.19f,.32f,.11f}};
    ground.box({0,-.22f,0},{111,.1f,111},kTop);
    for (auto& vertex:trees) vertex.pos+=centre;
    lab.renderer.uploadCell({0,0},0,pack::indexedCell(trees),{},false,false);
    lab.renderer.stream(256u<<20,lab.now+=1.,{centre.x,centre.z});
    lab.now+=1.;
    const auto frame=[&](double t,const char* name,glm::vec3 aim,float glow=0.f,bool storm=false) {
        auto light=dayclock::at(t);
        light.skyglow=glow;
        if (storm) light.weather={0.f,1.f,1.f,0.f};
        else light.sunshine=1.f;
        lab.renderer.setDaylight(light);
        const glm::vec3 eye(0,5.f,0);
        return lab.capture(view(eye,eye+aim,66.f),name,lab.now+1.);
    };
    const auto sunset=dayclock::kWest+glm::vec3(0,.47,0);
    const auto dawn=-dayclock::kWest+glm::vec3(0,.47,0);
    const auto moon=dayclock::at(825.).moon*glm::vec3(1,.43,1);
    return frame(60.,"morning",dawn) && frame(375.,"noon",dayclock::kNoon) &&
           frame(746.,"evening",sunset) && frame(765.,"sunset",sunset) &&
           frame(779.,"dusk",sunset) && frame(799.,"moonrise",dawn) &&
           frame(825.,"night",moon) && frame(825.,"city",moon,1.f) &&
           frame(825.,"storm",moon,0.f,true) && frame(855.,"moonset",sunset) &&
           frame(887.,"sunrise",dawn) && frame(899.,"daybreak",dawn);
}
}
