#pragma once

#include "vehicle.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace police {

// Local x follows the approach lane and positive y points out of the bay.
// An arriving cruiser follows the arc with its rear axle, so the body
// straightens before either wing mirror reaches the posts.
struct Garage {
    glm::dvec2 mouth{},front{0,1},along{1,0};
    double lane=0.,depth=0.;

    double radius() const { return std::clamp(lane-1.6,5.7,7.); }
    double turnLength() const { return 1.5707963267948966*radius(); }

    glm::dvec2 local(glm::dvec2 at) const {
        const auto d=at-mouth;
        return {glm::dot(d,along),glm::dot(d,front)};
    }

    glm::dvec2 point(double s) const {
        const auto r=radius();
        if (s<=0.) return mouth+along*(s-r)+front*lane;
        if (s>=turnLength()) return mouth+front*(lane-r-(s-turnLength()));
        return mouth+along*(r*(std::sin(s/r)-1.))+front*(lane+r*(std::cos(s/r)-1.));
    }

    double station(glm::dvec2 p) const {
        const auto r=radius();
        const auto q=local(p);
        if (q.x<=-r) return q.x+r;
        if (q.y<=lane-r) return turnLength()+(lane-r-q.y);
        return r*std::atan2(q.x+r,q.y-lane+r);
    }

    bool parked(glm::dvec2 at) const {
        const auto q=local(at);
        return std::abs(q.x)<1.12 && q.y<.55-depth;
    }

    bool cleared(glm::dvec2 at) const { return local(at).x<-radius()-2.5; }

    phys::DriveInput guide(glm::dvec2 at,glm::dvec2 heading,float speed,float wheelbase,bool arrive) const {
        const auto rear=at-heading*(.5*wheelbase);
        const auto s=station(rear);
        const auto to=point(s+(arrive ? 3.1 : -3.1))-rear;
        const double side=heading.y*to.x-heading.x*to.y;
        const double turn=std::atan2(2.*wheelbase*side,std::max(.1,glm::dot(to,to)));
        const auto limit=phys::Vehicle::kMaxSteer/(1.+.06*std::abs(speed));
        const double remain=local(at).y+depth;
        const float target=!arrive ? 4.1f : s<-6. ? 5.2f : float(std::clamp(remain*.72,1.15,3.55));
        if (arrive && parked(at)) return {.handbrake=true,.brake=true};
        return {.throttle=std::clamp(.65f*(target-speed),0.f,.85f),
                .steer=float(std::clamp(-turn/limit,-1.,1.)),.brake=speed>target+.25f};
    }
};

}
