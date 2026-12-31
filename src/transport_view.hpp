#pragma once
#include "air_travel.hpp"
#include "province.hpp"
#include "desert_view.hpp"
#include "desert_village_view.hpp"
#include "local_rail_view.hpp"

namespace views {
inline std::optional<View> transportView(View v,const town::Plan& plan) {
    const std::string_view name=v.name;
    if (name=="stone-quay" || name.starts_with("iberian")) {
        for (bool local:{true,false}) for (const auto& h:plan.harbours()) {
            if (name=="stone-quay" ? h.terminal() : !h.iberian()) continue;
            if (local && plan.frame().streaming && town::province::cell(h.shore)!=plan.frame().province) continue;
            const auto at=[&](double x,double y,double z) {
                const auto p=h.at(x,z);
                return glm::vec3(p.x,h.deck+y-plan.island().ground(p),p.y);
            };
            if (name=="stone-quay") return View{v.name,at(-40.,1.4,17.),at(-7.,.34,6.),v.fov};
            if (name=="iberian-court") return View{v.name,at(39.,2.15,-112.),at(43.,6.7,-159.),v.fov};
            if (name=="iberian-hall") return View{v.name,at(18.,1.74,-174.),at(56.,3.92,-176.),v.fov};
            return View{v.name,at(172.,150.,139.),at(0.,2.,-110.),v.fov};
        }
    }
    if (name=="port-yard" || name=="port-marina") for(const auto& h:plan.harbours()) {
        const bool marina=name=="port-marina";
        if(marina ? h.terminal() : !h.cargo()) continue;
        const auto pos=[&](double x,double y,double z) {
            const auto p=h.at(x,z);
            return glm::vec3(p.x,h.deck+y-plan.island().ground(p),p.y);
        };
        if (marina) return View{v.name,pos(44.,13.,48.),pos(-19.,2.,-23.),v.fov};
        return View{v.name,pos(-36.,3.,-188.),pos(-82.,5.,-216.),v.fov};
    }
    if (name=="desert-banks") {
        for (const auto& road:plan.roads().roads) {
            if (!road.highwayRoute() || road.pts.size()<10) continue;
            for (std::size_t k=3;k+3<road.pts.size();++k) {
                const auto p=(road.pts[k]+road.pts[k+1])*.5;
                const auto delta=road.pts[k+1]-road.pts[k];
                if (glm::length(delta)<24. || plan.island().shore(p)<500.) continue;
                const auto dir=glm::normalize(delta);
                const auto eye=p+glm::dvec2(-dir.y,dir.x)*(road.width*.5+14.)-dir*22.;
                const auto target=p+dir*11.;
                const double lift=std::max(0.,plan.island().ground(p)-plan.island().ground(eye));
                return View{v.name,{eye.x,lift+8.,eye.y},{target.x,1.3,target.y},v.fov};
            }
        }
        return v;
    }
    if (name=="dunes" || name=="oasis" || name=="cactus") return desertView(v,plan);
    if (name=="desert-village" || name=="desert-door" || name=="desert-fort") return desertVillageView(v,plan);
    if (name=="local-abutment" || name=="bridge-bank" || name=="local-regional" ||
        name=="local-switch" || name=="local-level") return localRailView(v,plan);
    if (name=="local-station" || name=="local-platform" || name=="local-crossing" || name=="local-interchange") return localRailView(v,plan);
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
