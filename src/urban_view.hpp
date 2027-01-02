#pragma once

#include "views.hpp"
#include "horse.hpp"
#include <limits>

namespace views {

inline View horseView(View view,const horse::Pair& pair) {
    const auto& trail=pair.trails[std::string_view(view.name)=="horse-country"];
    if (trail.radii.x==0.) {
        const auto p=pair.plan.startCentre();
        return {view.name,{float(p.x+16.),68,float(p.y+34.)},{float(p.x),2,float(p.y)},view.fov};
    }
    const auto pose=trail.pose(pair.plan,0);
    const auto f=pose.direction,r=glm::dvec2(f.y,-f.x);
    const auto point=[&](glm::dvec2 d,double y){
        const auto p=glm::dvec2(pose.origin.x,pose.origin.z)+trail.size()*d;
        return glm::vec3(p.x,pose.origin.y+trail.size()*y-pair.plan.island().ground(p),p.y);
    };
    view.pos=point(f*.88+r*(trail.giant ? 1.72 : 1.32),trail.giant ? .72 : .34);
    view.target=point(.09*f,.49);
    return view;
}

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

    if (name.starts_with("apartment")) {
        struct Home { glm::dvec2 gate,front,door; int plot,levels; };
        std::vector<Home> homes;
        const auto inspect=[&](glm::dvec2 anchor) {
            const auto centre=grid::cellAt(anchor.x,anchor.y);
            for (int dx=-1;dx<=1;++dx) for (int dz=-1;dz<=1;++dz) {
                const grid::CellCoord cell{centre.x+dx,centre.z+dz};
                for (const auto& b:gen::planCell(plan,cell)) if (b.apartments) {
                    const auto mid=grid::cellOrigin(cell)+glm::dvec2(b.centre);
                    const auto door=mid+glm::dvec2(b.walk.at(0.f));
                    homes.push_back({mid+glm::dvec2(b.walk.at(1.f)),b.forward,door,b.plot,b.apartments});
                }
            }
        };
        inspect(start);
        for (const auto& city:plan.metro().metros()) {
            if (homes.size()>20) break;
            inspect(city.centre);
        }
        double best=-1.;
        for (const auto& h:homes) for (double sign:{-1.,1.}) {
            const glm::dvec2 side=sign*glm::dvec2(h.front.y,-h.front.x);
            double score=0.;
            for (const auto& p:homes) {
                const auto x=glm::dot(p.gate-h.gate,side),z=glm::dot(p.gate-h.gate,h.front);
                if (x<-.001 || x>102. || std::abs(z)>6. || glm::dot(h.front,p.front)<.99) continue;
                score+=(1.-x/125.)*(h.plot==p.plot ? 1.65 : 1.)+.05*p.levels;
            }
            if (score<=best) continue;
            best=score;
            const auto eye=h.gate+8.9*h.front;
            view.pos=at(eye,1.82);
            view.target=at(h.door+18.*side,6.6);
            if (name=="apartment-roofs") {
                view.pos=at(eye-21.*side+38.*h.front,53.);
                view.target=at(h.door+29.*side,6.);
            } else if (name=="apartment-entry") {
                view.pos=at(h.gate+4.*h.front+2.1*side,1.73);
                view.target=at(h.door,3.8);
            }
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
