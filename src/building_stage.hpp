#pragma once
#include "gen/building_condition.hpp"
#include "vehicle_stage.hpp"

namespace building_lab {
// Deliberately oversample rare finishes for close inspection. A second
// camera and the same seed at LOD1 make changes to facade detail repeatable.
inline bool run(SDL_Window* window, const std::string& path, const char* shaders, std::uint64_t seed) {
    using T=gen::BuildingType;
    using C=gen::Condition;
    StudyCapture lab;
    if (!lab.init(window,path,shaders)) return false;
    struct Example { T type; C state; const char* name; };
    for (const auto& e : {
        Example{T::Villa,C::Maintained,"villa"}, {T::Victorian,C::Maintained,"house"},
        {T::Villa,C::Worn,"villa-worn"}, {T::Victorian,C::Neglected,"house-neglected"},
        {T::Loft,C::Worn,"loft"}, {T::Office,C::Maintained,"office"},
        {T::HighRise,C::Maintained,"tower"}, {T::HighRise,C::Worn,"tower-worn"},
        {T::Warehouse,C::Neglected,"warehouse"}, {T::Barn,C::Neglected,"barn"}}) {
        auto key=seed;
        while (gen::buildingCondition(e.type,key)!=e.state) ++key;
        const float span=e.type==T::HighRise ? 18.f : e.type==T::Warehouse ? 23.f : 13.f;
        const auto model=gen::randomBuilding(e.type,key,{{-span,-span},{span,span}},0);
        const auto box=gen::footprintOf(model);
        const auto mid=box.centre();
        const float size=glm::max(box.size().x,box.size().y);
        const float y=e.type==T::HighRise ? 13.f : e.type==T::Office || e.type==T::Loft ? 8.f : 3.8f;
        const glm::vec3 target(mid.x,y,mid.y);
        const auto front=vehicle_lab::view(target+glm::vec3(.69f*size,3.f,1.32f*size),target,45);
        const auto detail=vehicle_lab::view({mid.x+5.f,1.78f,box.max.y+9.f},{mid.x,3.f,box.max.y-1.f},50);
        for (int lod : {0,1}) {
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            gen::generateBuilding(m,model,lod);
            vehicle_lab::platform(lab,std::move(vertices));
            if (!lab.capture(front,std::string(e.name)+(lod?"-mid":""),lab.now)) return false;
            if (!lod && !lab.capture(detail,std::string(e.name)+"-detail",lab.now)) return false;
        }
    }
    return true;
}
}
