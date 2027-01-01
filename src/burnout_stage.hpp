#pragma once

#include "vehicle_stage.hpp"
#include "daylight.hpp"

namespace vehicle_lab {

// A short stretch of wet boulevard between glass towers. Street lamps use
// the same cell light list as the town, with cool and warm pools alternating.
inline bool burnoutStudy(SDL_Window* window,const std::string& path,const char* shaders,std::uint64_t seed) {
    StudyCapture lab;
    if (!lab.init(window,path,shaders)) return false;
    auto light=dayclock::at(2440.);
    light.skyglow=1.f;
    light.weather={0,.68f,.32f,0};
    lab.renderer.setDaylight(light);
    std::vector<Vertex> street;
    MeshBuilder m(street);
    m.surface={Material::Asphalt};
    m.box({0,-.08f,0},{9,.08f,120},kTop);
    // A dirt patch farther down the test strip for the matching Formula shots.
    m.surface={Material::DirtTrack,{1.f,.92f,.8f}};
    m.box({0,.006f,60.f},{8.5f,.007f,18.f},kTop);
    std::vector<glm::vec4> lamps;
    for (float side:{-1.f,1.f}) {
        m.surface={Material::Paving};
        m.box({side*29,.01f,0},{20,.12f,117},kNoBottom);
        m.surface={Material::Kerb};
        m.box({side*9,0,0},{.09f,.154f,117},kNoBottom);
        m.surface={Material::TrimPaint,{.84f,.84f,.78f}};
        m.box({side*8.6f,0,0},{.06f,.005f,120},kTop);
        for (int i=-14;i<=14;++i)
            m.box({side*2.35f,0,i*8.f+3.f},{.062f,.005f,1.85f},kTop);
        for (int i=-3;i<=3;++i) {
            const float x=side*33.f,z=i*33.f+6.f;
            const gen::Footprint lot{{x-17.f,z-16.f},{x+17.f,z+16.f}};
            auto tower=gen::randomBuilding(gen::BuildingType::HighRise,seed++,lot,side<0 ? 1 : 3);
            gen::generateBuilding(m,tower,std::abs(i)>1 ? 1 : 0);
            const glm::vec3 neon=i%2 ? glm::vec3(.99f,.16f,.034f) : glm::vec3(.06f,.69f,1.f);
            m.surface={Material::Aluminum,{.045f,.055f,.065f}};
            m.box({side*15.3f,4.32f,z},{.96f,.14f,14.f});
            m.surface={Material::Lamp,neon};
            m.box({side*14.31f,4.33f,z},{.035f,.055f,13.95f});
            for (float end:{-1.f,1.f}) {
                const float along=z+end*13.9f;
                m.surface={Material::Aluminum,{.065f,.081f,.094f}};
                m.box({side*14.72f,2.1f,along},{.17f,2.1f,.18f});
                m.surface={Material::Lamp,neon};
                m.box({side*14.531f,2.12f,along},{.02f,2.07f,.091f});
            }
        }
        const float end=side*98.f;
        const gen::Footprint lot{{-15.5f,end-15.f},{15.5f,end+15.f}};
        gen::generateBuilding(m,gen::randomBuilding(gen::BuildingType::HighRise,seed++,lot,side<0 ? 0 : 2),1);
        for (int i=-4;i<=4;++i) {
            const float z=i*20.f+side*2.f;
            m.surface={Material::Aluminum,{.086f,.09f,.107f}};
            m.box({side*9.52f,3.54f,z},{.085f,3.54f,.085f});
            m.box({side*5.96f,7.04f,z},{3.59f,.069f,.086f});
            m.surface={Material::Lamp,{.76f,.9f,1.f}};
            m.box({side*3.44f,6.93f,z},{1.15f,.055f,.16f});
            lamps.emplace_back(centre+glm::vec3(side*3.44f,6.91f,z),1.58f);
            lamps.emplace_back(centre+glm::vec3(side*2.7f,4.2f,z),.78f);
        }
    }
    for (auto& vertex:street) vertex.pos+=centre;
    auto mesh=pack::indexedCell(street);
    mesh.lamps.insert(mesh.lamps.end(),lamps.begin(),lamps.end());
    lab.renderer.uploadCell({0,0},0,std::move(mesh),{},false,false);
    lab.renderer.stream(256u<<20,lab.now+=1.,{centre.x,centre.z});
    lab.now+=1.;
    return skidStudy(lab,centre,view,true);
}

}
