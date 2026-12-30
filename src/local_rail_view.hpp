#pragma once

#include "plan.hpp"
#include "views.hpp"

namespace views {
inline View localRailView(View v,const town::Plan& plan) {
    const auto& rail=plan.localRail();
    const auto point=[&](glm::dvec2 at,double h) {
        return glm::vec3(at.x,h-plan.island().ground(at),at.y);
    };
    const std::string_view name=v.name;
    if (name=="local-crossing") for (const auto& line:rail.lines) if (!line.signs.empty()) {
        const auto& x=line.signs.front();
        return {v.name,point(x.centre+x.along*17.,x.height+2.7),point(x.centre,x.height+.45),63.f};
    }
    for (bool rural:{true,false}) for (const auto& stop:rail.stations) {
        if (stop.s!=0. || stop.interchange!=(name=="local-interchange")) continue;
        const auto& line=rail.lines[stop.line].route;
        const auto p=line.at(stop.s);
        const auto h=line.heightAt(stop.s);
        if (rural && !stop.interchange && (h-plan.island().ground(p)>3. || plan.railway().distance(p,100.)<100.)) continue;
        const auto side=stop.platform.right;
        if (stop.interchange)
            return {v.name,point(p+side*2.-line.dir(stop.s)*56.,h+29.),point(p+side*12.,h+1.),62.f};
        const auto along=line.dir(stop.s);
        if (name=="local-platform")
            return {v.name,point(p+side*2.7+along*7.9,h+2.44),point(p+side*4.26,h+2.47),63.f};
        return {v.name,point(p-side*13.+along*35.,h+5.4),point(p+side*2.+along*12.,h+1.6),59.f};
    }
    return v;
}
}
