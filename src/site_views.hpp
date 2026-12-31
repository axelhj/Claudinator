#pragma once

#include "armoury_view.hpp"
#include "district_view.hpp"
#include "borough_view.hpp"
#include "province_view.hpp"
#include "formula_view.hpp"
#include "express_view.hpp"
#include "ridge_view.hpp"
#include "transport_view.hpp"
#include "urban_view.hpp"
#include "woodland_view.hpp"

namespace views {

inline std::optional<View> surveySiteView(View view,const town::Plan& plan) {
    const std::string_view name=view.name;
    if (name.starts_with("valley-") || name.starts_with("strait-")) {
        for (auto v:{&view.pos,&view.target}) v->y-=float(plan.island().ground({v->x,v->z}));
        return view;
    }
    if (name.starts_with("abandoned-")) {
        const auto sites=town::abandoned::sites(plan);
        if (sites.empty()) return std::nullopt;
        const auto& a=*std::min_element(sites.begin(),sites.end(),[&](const auto& x,const auto& y) {
            return glm::distance(x.centre,plan.startCentre())<glm::distance(y.centre,plan.startCentre());
        });
        const auto at=[&](double u,double v,double h) {
            const auto p=glm::dvec2(glm::vec2(a.at(u,v)));
            return glm::vec3(p.x,a.stand().y+h-plan.island().ground(p),p.y);
        };
        if (name=="abandoned-strip") {
            view.pos=at(-391.,161.,174.);
            view.target=at(-84.,0.,0.);
        } else if (name=="abandoned-wing") {
            view.pos=at(-319.,-43.,6.);
            view.target=at(a.bay,-4.,5.3);
        } else if (name=="abandoned-bay") {
            view.pos=at(a.bay-12.,-14.5,2.4);
            view.target=at(a.bay+3.,0.,3.49);
        } else {
            view.pos=at(a.bay+48.,-9.,2.15);
            view.target=at(a.bay+12.,0.,5.4);
        }
        return view;
    }
    if (name.starts_with("express-")) return expressView(view,plan);
    if (name.starts_with("gun-")) return armouryView(view,plan);
    if (name.starts_with("formula-")) return formulaView(view,plan);
    if (name=="ridge-highway" || name=="ridge-pier" || name=="ridge-shoulder") return ridgePassView(view,plan);
    if (name=="bearing-road" || name=="bearing-joint") return ridgePassView(view,plan);
    if (name=="ridge-summit" || name=="ridge-viaduct" || name=="ridge-cut") return ridgePassView(view,plan);
    if (name.starts_with("wood-")) return woodland(view,plan);
    if (name.starts_with("hedge-")) return gardenHedge(view,plan);
    if (name.starts_with("district-borough")) return boroughView(view,plan);
    if (name.starts_with("district-") && name!="district-survey") return districtView(view,plan);
    if (name=="river-basin" || name=="headwaters") return basinView(view,plan);
    if (name=="market-square" || name=="campus" || name=="road-services") return provinceView(view,plan);
    if (name.starts_with("market-") || name.starts_with("square-") || name.starts_with("apartment"))
        return townStreet(view,plan);
    return transportView(view,plan);
}
}
