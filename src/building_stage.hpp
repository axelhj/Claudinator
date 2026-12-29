#pragma once
#include "gen/building_condition.hpp"
#include "vehicle_stage.hpp"
#include "lobby_preview.hpp"
#include "daylight.hpp"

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
            const auto entrance = std::string(e.name) + "-detail";
            if (!lod && !lab.capture(detail, entrance, lab.now)) return false;
            if (!lod && (e.type == T::Loft || e.type == T::Villa ||
                         e.type == T::Victorian || e.type == T::Office)) {
                lab.renderer.setDaylight(dayclock::at(dayclock::kDay + 60.));
                if (!lab.capture(detail, entrance + "-night", lab.now)) return false;
                lab.renderer.setDaylight(dayclock::at(0.));
            }
            if (e.type != T::HighRise && e.type != T::Office) continue;
            if (lod) {
                if (e.type==T::HighRise && !lab.capture(detail, entrance + "-mid", lab.now)) return false;
                continue;
            }
            gen::Placement building;
            building.type = e.type;
            building.seed = key;
            building.lot = {{-span,-span},{span,span}};
            building.footprint = box;
            building.centre = {vehicle_lab::centre.x, vehicle_lab::centre.z};
            building.base = vehicle_lab::centre.y;
            auto plan = gen::interiorPlan(building, {0,0});
            if (!plan) return false;
            if (e.type==T::Office) {
                // Same sightline before and after a shot from the upper office.
                const auto& f=plan->floors[std::min<std::size_t>(1,plan->floors.size()-1)];
                const auto wall=footprintWalls(f.bounds.min,f.bounds.max,f.base)[0];
                const float edge=std::min(f.facade.corner,wall.width*.25f);
                const auto bays=repeatAlong(wall.width-2.f*edge,f.facade.bay);
                const float x=edge+bays.centre(std::max(0,bays.count/2-1));
                const auto pane=wall.frame.at(x,1.4f,-.1f);
                if (!plan->breakWindow(plan->world(pane))) return false;
                const auto street=vehicle_lab::view(pane+glm::vec3(-.72f,.95f,3.8f),pane+glm::vec3(0,.14f,0),49.f);
                if (!lab.capture(street,"office-glass",lab.now)) return false;
                lab.renderer.setInterior(&*plan,-1,1.f);
                if (!lab.capture(street,"office-broken",lab.now)) return false;
                lab.renderer.setInterior(nullptr,0);
                continue;
            }
            float blend = 0.f;
            for (int frame = 1; frame <= 30; ++frame) {
                blend = lobby::advance(blend, 1.f, 1.f / 60.f);
                if (frame % 10) continue;
                lab.renderer.setInterior(&*plan, -1, glm::smoothstep(0.f, 1.f, blend));
                if (!lab.capture(detail, entrance + "-" + std::to_string(frame), lab.now + 10./60.)) return false;
            }
            lab.renderer.setDaylight(dayclock::at(dayclock::kDay + 60.));
            if (!lab.capture(detail, entrance + "-night", lab.now)) return false;
            lab.renderer.setDaylight(dayclock::at(0.));
            lab.renderer.setInterior(nullptr, 0);
        }
    }
    return true;
}
}
