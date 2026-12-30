#pragma once

#include "views.hpp"
#include <limits>

namespace views {

// Compare an ordinary square and a fitted row at street and rooftop height.
// The camera follows real lots, even when a new map changes their locations.
inline View townStreet(View view,const town::Plan& plan) {
    const std::string_view name=view.name;
    const auto start=plan.startCentre();
    auto at=[](glm::dvec2 p,double h){return glm::vec3(p.x,h,p.y);};
    view.pos=at(start+glm::dvec2(16,34),68);
    view.target=at(start,2);
    if (name=="square-overview" || name=="square-walk") {
        double nearest=std::numeric_limits<double>::max();
        for(const auto& plot:plan.plots()) if(plot.square && glm::distance(start,plot.centre)<nearest) {
            nearest=glm::distance(start,plot.centre);
            const auto eye=plot.centre+.18*plot.size.x*plot.right()+.29*plot.size.y*plot.front;
            view.pos=name=="square-walk" ? at(eye,1.88) : at(eye+10.*plot.front,plot.size.y*.91);
            view.target=at(plot.centre,1.5);
        }
        return view;
    }

    struct Site {
        glm::dvec2 gate,front;
        bool shop;
    };
    std::vector<Site> row;
    const auto centre=grid::cellAt(start.x,start.y);
    for(int dx=-1;dx<=1;++dx) for(int dz=-1;dz<=1;++dz) {
        const grid::CellCoord cell{centre.x+dx,centre.z+dz};
        for(const auto& b:gen::planCell(plan,cell)) if(b.rowFloors) {
            const auto gate=grid::cellOrigin(cell)+glm::dvec2(b.centre+b.walk.at(1.f));
            row.push_back({gate,b.forward,b.model().office.shops});
        }
    }

    double best=-1;
    for(const auto& s:row) for(double sign:{-1.,1.}) {
        const auto side=sign*glm::dvec2(s.front.y,-s.front.x);
        double score=0.;
        for(const auto& t:row) {
            const double x=glm::dot(t.gate-s.gate,side),z=glm::dot(t.gate-s.gate,s.front);
            if(x<0 || x>96. || z< -2. || z>29.) continue;
            const double align=glm::dot(t.front,s.front);
            if((std::abs(z)<2. && align>.99) || (z>6. && align<-.99))
                score+=(1.-x/130.)*(t.shop ? 1.24 : 1.);
        }
        if(score<=best) continue;
        best=score;
        // Stay in the walk's clear strip between the stoops and
        // parked vans, then look obliquely down the shopping street.
        const auto eye=s.gate+1.49*s.front;
        view.pos=at(eye,1.76);
        view.target=at(eye+24.*side+7.*s.front,5.15);
        if(name=="market-roofs") {
            view.pos=at(eye-26.*side+31.*s.front,61.);
            view.target=at(eye+26.*side,6.);
        } else if(name=="market-cross") {
            view.pos=at(s.gate+9.5*s.front,1.7);
            view.target=at(s.gate+5.*side,4.);
        }
    }
    return view;
}

}
