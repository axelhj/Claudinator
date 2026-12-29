#pragma once
#include "air_travel.hpp"
#include "desert_view.hpp"
#include "desert_village_view.hpp"
#include "local_rail_view.hpp"

namespace views {
inline std::optional<View> transportView(View v,const town::Plan& plan) {
    const std::string_view name=v.name;
    if (name=="dunes" || name=="oasis" || name=="cactus") return desertView(v,plan);
    if (name=="desert-village" || name=="desert-door" || name=="desert-fort") return desertVillageView(v,plan);
    if (name=="local-station" || name=="local-crossing" || name=="local-interchange") return localRailView(v,plan);
    if (name!="terminal" && name!="terminal-hall" && name!="air-tickets") return {};
    const auto fields=town::travel::gateways(plan);
    if (fields.empty()) return v;
    const auto& a=*fields.front();
    const auto pos=[&](double x,double y,double z) {
        const auto p=a.at(x-18.,z+a.apronTo()-25.);
        return glm::vec3(p.x,a.height+y-plan.island().ground(p),p.y);
    };
    if (name=="air-tickets") return View{v.name,pos(5,1.66,4.5),pos(4,1.59,1.5),65.f};
    if (name=="terminal-hall") return View{v.name,pos(22,2.1,3.8),pos(1,2.5,-1),71.f};
    return View{v.name,pos(35,9.3,34),pos(-5,5,0),65.f};
}
}
