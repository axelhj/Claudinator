#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace weapons {

// Signal rounds climb ballistically. A small drogue opens on the way
// down, arresting the fall and carrying the light with the wind.
struct Flare {
    static constexpr double kLife=27., kLaunch=64., kAfterglow=3.;
    glm::dvec3 position,velocity;
    double age=0.,nextPuff=0.;
    bool resting=false;

    bool alive() const { return age<kLife; }
    void land(glm::dvec3 point) {
        position=point;
        velocity={};
        resting=true;
        age=std::max(age,kLife-kAfterglow);
    }
    void advance(double dt,glm::dvec2 wind) {
        // Integrate linear drag exactly. Split the step at deployment
        // so a long frame cannot gain altitude or miss the slowdown.
        while (dt>0.) {
            const bool falling=age>=.9 && velocity.y<=0.;
            const double drag=falling ? 1.65 : .16;
            const glm::dvec3 terminal(wind.x,-9.81/drag,wind.y);
            double h=dt;
            if (!falling && !resting) {
                const double apex=std::log1p(std::max(0.,velocity.y)*drag/9.81)/drag;
                h=std::min(dt,std::max(.9-age,apex)+1.e-9);
            }
            if (!resting) {
                const auto relative=velocity-terminal;
                const double gain=-std::expm1(-drag*h);
                position+=h*terminal+relative*(gain/drag);
                velocity-=gain*relative;
            }
            age+=h;
            dt-=h;
        }
    }
};

}
