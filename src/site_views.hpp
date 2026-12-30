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

// Survey cameras select a real site on the current procedural map.
inline std::optional<View> surveySiteView(View view,const town::Plan& plan) {
    const std::string_view name=view.name;
    // The bridge regressions are specified in absolute metres.
    // Keep the eye fixed while editing the river banks and road grades.
    if (name.starts_with("valley-") || name.starts_with("strait-")) {
        for (auto v:{&view.pos,&view.target}) v->y-=float(plan.island().ground({v->x,v->z}));
        return view;
    }
    if (name.starts_with("express-")) return expressView(view,plan);
    if (name.starts_with("gun-")) return armouryView(view,plan);
    if (name.starts_with("formula-")) return formulaView(view,plan);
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
