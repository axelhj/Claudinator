#pragma once

#include "plan.hpp"
#include "province_survey.hpp"
#include "views.hpp"
#include <cstdio>

namespace views {

// Launch the free camera just beyond a real road boundary. The normal
// game loop must replace the window and preserve this exact camera.
inline View provinceCrossing(const town::Plan& plan,const View& original) {
    using namespace town::province;
    const auto c=centre(plan.frame().province);
    Point eye=c+Point(span*.5+3000.,0.),heading(1.,0.);
    double nearest=1.e10;
    for (const auto& road:plan.roads().roads) {
        if (!road.continental || road.pts.size()<2) continue;
        for (std::size_t i=1;i<road.pts.size();++i) {
            const auto p=road.pts[i],d=p-c;
            if (d.x<span*.5+2600. || d.x>span*.5+11000. || std::abs(d.y)>span*.47) continue;
            const auto direction=p-road.pts[i-1];
            if (glm::length(direction)<5.) continue;
            const double score=d.x+std::abs(d.y)*.055;
            if (score>=nearest) continue;
            nearest=score;
            eye=p;
            heading=glm::normalize(direction)*(direction.x>0.?1.:-1.);
        }
    }
    const auto look=eye+heading*190.;
    std::printf("Road crossing from (%d,%d), eye %.2f %.2f\n",plan.frame().province.x,plan.frame().province.y,eye.x,eye.y);
    return {original.name,{float(eye.x),84.f,float(eye.y)},{float(look.x),6.f,float(look.y)},original.fov};
}

} // namespace views
