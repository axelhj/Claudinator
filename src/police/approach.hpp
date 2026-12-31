#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace police {

// Treat a stopped vehicle as a rectangle expanded by the pedestrian's
// radius. Choose the shorter visible route around the bonnet or boot.
struct Obstruction {
    glm::dvec2 centre,heading,half;

    auto side() const { return glm::dvec2(heading.y,-heading.x); }
    glm::dvec2 local(glm::dvec2 p) const {
        return {glm::dot(p-centre,side()),glm::dot(p-centre,heading)};
    }
    glm::dvec2 world(glm::dvec2 q) const { return centre+side()*q.x+heading*q.y; }

    bool crosses(glm::dvec2 a,glm::dvec2 b) const {
        double lo=0.,hi=1.;
        for (int i=0;i<2;++i) {
            const double step=b[i]-a[i];
            if (std::abs(step)<1.e-7) {
                if (std::abs(a[i])>=half[i]) return false;
                continue;
            }
            const auto t0=(-half[i]-a[i])/step,t1=(half[i]-a[i])/step;
            lo=std::max(lo,std::min(t0,t1));
            hi=std::min(hi,std::max(t0,t1));
        }
        return hi>lo+1.e-6;
    }

    glm::dvec2 next(glm::dvec2 from,glm::dvec2 goal) const {
        const auto here=local(from);
        auto there=local(goal);
        if (!crosses(here,there)) return goal;
        const auto escape=[&](glm::dvec2 p) {
            const auto clearance=half-glm::abs(p);
            const int axis=clearance.x<clearance.y ? 0 : 1;
            p[axis]=std::copysign(half[axis]+.18,p[axis]);
            return p;
        };
        if (glm::all(glm::lessThan(glm::abs(here),half))) return world(escape(here));
        if (glm::all(glm::lessThan(glm::abs(there),half))) {
            there=escape(there);
            if (!crosses(here,there)) return world(there);
        }
        const auto h=half+.16;
        const std::array<glm::dvec2,4> corners{h,glm::dvec2(-h.x,h.y),-h,glm::dvec2(h.x,-h.y)};
        double cost=1.e10;
        auto next=here;
        for (int i=0;i<4;++i) {
            const auto a=corners[i];
            if (glm::distance(here,a)<.07 || crosses(here,a)) continue;
            for (int j:{i,(i+1)%4,(i+3)%4}) {
                const auto b=corners[j];
                if (crosses(b,there)) continue;
                const auto d=glm::distance(here,a)+glm::distance(a,b)+glm::distance(b,there);
                if (d<cost) cost=d,next=a;
            }
        }
        return world(next);
    }
};

}
