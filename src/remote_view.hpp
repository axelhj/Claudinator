#pragma once

#include "views.hpp"

namespace views {
inline View remoteField(View v, const town::Plan& plan) {
    // Look across the apron from the runway edge, with both aircraft
    // in front of the hangar and the pair of barracks to one side.
    double best=-1e9;
    for (const auto& a:plan.airfields()) {
        if (!a.military || a.town>=0) continue;
        double relief=0.;
        for (const auto d:{450.,1000.,2000.,3500.})
            for (const auto lateral:{-.55,0.,.55})
                relief+=std::clamp((plan.island().ground(a.at(d*lateral,d))-a.height)/d,-.1,.2);
        if (relief<=best) continue;
        best=relief;
        const auto eye=a.at(-58.,18.), focus=a.at(-65.,106.);
        v.pos={float(eye.x),23.f,float(eye.y)};
        v.target={float(focus.x),3.f,float(focus.y)};
        v.fov=55.f;
    }
    return v;
}
} // namespace views
