#pragma once

#include "daylight.hpp"
#include "gen/building_condition.hpp"
#include "gen/tower_style.hpp"
#include "vehicle_stage.hpp"

#include <optional>

namespace building_lab {
namespace exhibit {

using Style=gen::towers::Style;
struct Site {
    const char* name;
    Style style;
    glm::vec2 half;
};

constexpr Site sites[]={
    {"deco",Style::Deco,{17.f,19.f}},
    {"sail",Style::Sail,{20.f,18.f}},
    {"arcade",Style::Arcade,{19.f,17.f}},
    {"truss",Style::Truss,{21.f,19.5f}},
    {"pagoda",Style::Pagoda,{18.f,18.f}},
    {"lantern",Style::Lantern,{18.f,19.f}},
    {"twins",Style::Twins,{21.f,19.5f}}
};

inline std::optional<gen::BuildingParams> choose(const Site& site,std::uint64_t seed) {
    for (int attempt=0;attempt<2048;++attempt) {
        auto model=gen::randomBuilding(gen::BuildingType::HighRise,seed,{-site.half,site.half},0);
        const auto& p=model.highRise;
        if (p.floors>=23 && p.floors<=43 && gen::towers::style(p)==site.style &&
            gen::buildingCondition(gen::BuildingType::HighRise,seed)==gen::Condition::Maintained)
            return model;
        ++seed;
    }
    return {};
}

// Measure the projected angle of every vertex, including masts. Keeping
// a fixed three-quarter bearing and fitting the vertical field of view
// leaves equal space above the crown and below the front steps.
inline Camera fit(const std::vector<Vertex>& v,float h,bool group=false) {
    const auto out=group ? glm::vec2(0,1) : glm::normalize(glm::vec2(.65f,1.f));
    const auto distance=group ? 485.f : h*1.66f;
    const auto eye=glm::vec3(out.x*distance,h*(group ? .59f : 1.38f),out.y*distance);
    float top=2.f,bottom=-2.f;
    for (const auto& vert:v) {
        const auto d=eye-vert.pos;
        const auto angle=std::atan2(d.y,glm::dot(out,glm::vec2(d.x,d.z)));
        top=std::min(top,angle);
        bottom=std::max(bottom,angle);
    }
    const auto y=eye.y-distance*std::tan(.5f*(top+bottom));
    const float fov=glm::degrees(bottom-top)*1.16f;
    return vehicle_lab::view(eye,{0,y,0},group ? std::max(fov,27.7f) : fov);
}

inline void present(StudyCapture& lab,std::vector<Vertex> model,int count=1) {
    MeshBuilder m(model);
    m.surface={Material::Concrete,{.63f,.655f,.7f}};
    m.box({0,-.42f,0},{3560,.1f,3560},kTop);
    m.surface={Material::Asphalt,{.74f,.758f,.797f}};
    m.box({0,-.27f,0},{count*32.f,.10f,32.f},kTop);
    for (int i=0;i<count;++i) {
        const float x=54.f*(i-(count-1)*.5f);
        m.surface={Material::Paving,{.83f,.798f,.73f}};
        m.box({x,-.12f,0},{23.f,.12f,23.f});
        m.surface={Material::Concrete,{.94f,.921f,.887f}};
        for (float s:{-1.f,1.f}) {
            m.box({x+s*23.12f,-.119f,0},{.12f,.13f,23.24f});
            m.box({x,-.119f,s*23.12f},{23.f,.13f,.12f});
        }
        m.surface={Material::TrimPaint,{1.f,.956f,.834f}};
        for (int k=-4;k<=4;++k)
            m.box({x+k*5.f,-.164f,27.6f},{1.37f,.005f,.053f},kTop);
    }
    for (auto& vertex:model) vertex.pos+=vehicle_lab::centre;
    lab.renderer.uploadCell({0,0},0,pack::indexedCell(model),{},false,false);
    lab.renderer.stream(256u<<20,lab.now+=1.,{vehicle_lab::centre.x,vehicle_lab::centre.z});
    lab.now+=1.;
}
} // namespace exhibit

inline bool towers(SDL_Window* window,const std::string& path,const char* shaders,std::uint64_t seed) {
    StudyCapture lab;
    if (!lab.init(window,path,shaders)) return false;
    auto light=dayclock::at(195.);
    light.sunshine=1.f;
    lab.renderer.setDaylight(light);
    std::vector<Vertex> group;
    std::ofstream index(lab.dir/"towers.csv");
    index<<"style,seed,width,depth,tower_floors,height_m\n";
    float tallest=0.f;
    int i=0;
    for (const auto& site:exhibit::sites) {
        const auto model=exhibit::choose(site,seed);
        if (!model) return false;
        const auto& p=model->highRise;
        std::vector<Vertex> mesh;
        MeshBuilder m(mesh);
        gen::generateBuilding(m,*model,0);
        float h=0.f;
        for (const auto& v:mesh) h=std::max(h,v.pos.y);
        if (h<=0.f) return false;
        tallest=std::max(h,tallest);
        index<<site.name<<','<<p.seed<<','<<site.half.x*2.f<<','<<site.half.y*2.f<<','<<p.floors<<','<<h<<'\n';
        const auto full=exhibit::fit(mesh,h);
        const auto front=p.box.max.y;
        const auto entrance=vehicle_lab::view({10.f,3.4f,front+19.f},{0,6.1f,front-1.f},45.f);
        const auto crown=vehicle_lab::view({39.f,h+25.f,48.f},{0,h-11.f,0},30.f);
        const auto offset=54.f*(i++-3);
        for (auto v:mesh) {
            v.pos.x+=offset;
            group.push_back(v);
        }
        exhibit::present(lab,std::move(mesh));
        const std::string name=site.name;
        if (!lab.capture(full,name,lab.now) ||
            !lab.capture(entrance,name+"-entrance",lab.now) ||
            !lab.capture(crown,name+"-crown",lab.now)) return false;
    }
    const auto camera=exhibit::fit(group,tallest,true);
    exhibit::present(lab,std::move(group),i);
    return index && lab.capture(camera,"skyline",lab.now);
}
} // namespace building_lab
