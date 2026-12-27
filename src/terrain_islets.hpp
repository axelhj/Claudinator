#pragma once

#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace terrain {

// The foam, ground mesh, map, boat depth and collision queries must all
// sample the same shoreline. Positive distances are on the dry side.
struct Islet {
    glm::dvec2 centre, axis, half;
    double height, phase;

    double shore(glm::dvec2 p) const {
        const auto d = p-centre;
        const glm::dvec2 q(glm::dot(d,axis), d.y*axis.x-d.x*axis.y);
        const double radius = std::min(half.x,half.y)*.64;
        const auto wall = glm::abs(q)-half+radius;
        const double coast = radius-glm::length(glm::max(wall,0.))-std::min(0.,std::max(wall.x,wall.y));
        if (coast < -95.) return coast;
        // Irregular coves separated by short, rocky points.
        const double lobe = std::sin(.041*q.x+.023*q.y+phase)+std::cos(.019*q.x-.062*q.y-phase);
        const double detail=6.*lobe+2.7*std::sin(.113*q.x+.087*q.y+phase);
        return coast+detail*glm::smoothstep(-95.,-72.,coast);
    }
};

class IsletGroup {
    glm::dvec2 lo{1e18}, hi{-1e18};
    std::vector<Islet> islands;
public:
    void add(Islet island) {
        const double r = glm::length(island.half)+120.;
        lo = glm::min(lo,island.centre-r);
        hi = glm::max(hi,island.centre+r);
        islands.push_back(island);
    }
    bool near(glm::dvec2 p) const {
        return p.x>=lo.x && p.x<=hi.x && p.y>=lo.y && p.y<=hi.y;
    }
    double shore(glm::dvec2 p) const {
        double d = -1e9;
        for (const auto& island : islands) d = std::max(d,island.shore(p));
        return d;
    }
    template<class Sample>
    void shape(glm::dvec2 p, Sample& base) const {
        for (const auto& island : islands) {
            const double coast = island.shore(p);
            if (coast <= -84.) continue;
            const double h = coast >= 0. ? island.height*glm::smoothstep(0.,21.,coast) : coast*.31;
            base.shore = std::max(base.shore,coast);
            base.height = glm::mix(base.height,std::max(base.height,h),glm::smoothstep(-84.,-40.,coast));
            if (coast >= 0.) base.weight = {1.,0.,0.};
        }
    }
};

}
