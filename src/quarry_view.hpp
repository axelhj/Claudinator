#pragma once

#include "plan.hpp"
#include "province.hpp"
#include "quarry.hpp"
#include "view_catalogue.hpp"

#include <algorithm>
#include <string_view>

namespace views {

inline View quarryView(View view,const town::Plan& plan) {
    using Point=glm::dvec2;
    const auto& land=plan.island();
    if (!land.quarries() || land.quarries()->all().empty()) return view;
    const auto sites=land.quarries()->all();
    const std::string_view name=view.name;
    const auto origin=name=="quarry-wedge" && plan.frame().streaming ?
        town::province::centre(plan.frame().province) : plan.startCentre();
    const auto distance=[&](const auto& q) { return glm::distance(q.gate(),origin); };
    const auto& q=*std::min_element(sites.begin(),sites.end(),[&](const auto& a,const auto& b) {
        if (name=="quarry-wedge") {
            if (a.largeWedge()!=b.largeWedge()) return a.largeWedge();
            if (a.hillside!=b.hillside) return a.hillside;
        }
        return distance(a)<distance(b);
    });
    const auto point=[&](Point p,double h) {
        return glm::vec3(p.x,h-land.ground(p),p.y);
    };
    const Point pad(35.,-q.radius-37.);
    if (name=="quarry-wedge") {
        view.pos=point(q.world(Point(-.66,-1.85)*q.radius),q.top+.85*q.radius);
        view.target=point(q.world({0.,-.13*q.radius}),q.top+q.depth*.28);
    } else if (name=="quarry-loader") {
        const Point parked(78.,-q.radius-48.);
        view.pos=point(q.world(parked+Point(-7.3,8.1)),q.top+3.15);
        view.target=point(q.world(parked+Point(0.,.6)),q.top+1.63);
    } else if (name=="quarry-yard") {
        view.pos=point(q.world(pad+Point(56.,-38.)),q.top+15.2);
        view.target=point(q.world(pad+Point(17.,0.)),q.top+6.6);
    } else if (name=="quarry-floor") {
        view.pos=point(q.world({-27.,-12.}),q.floor()+2.55);
        view.target=point(q.world({0.,12.}),q.floor()+6.);
    } else if (name=="quarry-road") {
        view.pos=point(q.gate()-q.right()*9.,q.top+3.1);
        view.target=point(q.world(pad-Point(46.,0.)),q.top+3.8);
    } else if (name=="quarry-ramp") {
        view.pos=point(q.ramp(.17),q.rampHeight(.17)+2.25);
        view.target=point(q.ramp(.26),q.rampHeight(.26)+3.7);
    } else {
        const double range=name=="quarry-air" ? 3500. : 1.94*q.radius;
        const auto eye=q.world(Point(-.76,-.6)*range);
        view.pos=point(eye,std::max(q.top,land.ground(eye))+range*.78);
        view.target=point(q.world({0.,-q.radius*.14}),q.top-2.);
    }
    return view;
}
}
