#pragma once

#include "station_clearance.hpp"
#include "views.hpp"

namespace views {

// Aim for the deepest overlap of a real road and station hall. Prefer the
// city side of the crossing so the building and street are both visible.
inline View expressView(View v,const town::Plan& plan) {
    const auto& rail=plan.railway();
    double best=-1.e6;
    const auto name=std::string_view(v.name);
    for (const auto& stop:rail.stations) {
        const auto i=std::size_t(std::lround(stop.s/rail.step))%rail.pts.size();
        const town::ExpressHall hall(rail,i,stop.side);
        const auto nearby=plan.roadsNear(hall.centre-55.,hall.centre+55.);
        for (const auto& ref:nearby.roads) hall.roads(*ref.road,[&](glm::dvec2 a,glm::dvec2 b) {
            if (glm::distance(a,b)<.1) return;
            auto d=glm::normalize(b-a);
            const auto at=a+d*glm::clamp(glm::dot(hall.centre-a,d),0.,glm::distance(a,b));
            if (glm::dot(d,hall.across)<0.) d=-d;
            const auto x=hall.local(at);
            const auto score=std::min(6.5-std::abs(x.x),16.-std::abs(x.y))+
                             glm::dot(d,hall.across)+.06*std::min(10.,ref.road->width);
            if (score<=best) return;
            best=score;
            const auto pos=[](glm::dvec2 p,double h) {return glm::vec3(p.x,h,p.y);};
            const auto side=glm::dvec2(-d.y,d.x);
            if (name=="express-street")
                v={v.name,pos(at+19.*d,2.1),pos(at-5.*d,3.8),68.f};
            else if (name=="express-below")
                v={v.name,pos(at+4.*d,1.9),pos(at-22.*d,2.6),72.f};
            else v={v.name,pos(at+40.*d+24.*side,22.),pos(at,6.),61.f};
        });
    }
    return v;
}

} // namespace views
