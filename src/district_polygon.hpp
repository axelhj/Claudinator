#pragma once

#include "neighbourhood.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace town::blocks {

// A perimeter street with an inner court. Use a single deterministic
// survey for road intersections, setbacks and the corner shop entrances.
struct Polygon {
    struct Side {
        glm::dvec2 corner,gate;
    };
    int count;
    std::array<Side,5> outer{},inner{};

    static std::uint64_t seed(const Neighbourhood& h,std::uint64_t landSeed) {
        return rng::hash(landSeed,0xC047,int(h.centre.x),int(h.centre.y));
    }

    Polygon(const Neighbourhood& h,std::uint64_t landSeed):count(h.polygonSides) {
        Rng r(seed(h,landSeed));
        const auto u=h.u(),v=h.v();
        const double squeeze=r.uniform(.87f,.98f);
        const double scale=count==3 ? r.uniform(.37f,.41f) : r.uniform(.46f,.53f);
        const double turn=2.*std::numbers::pi/count;
        // The vertices lie on one ellipse, in angular order. This keeps
        // every corner convex, even after the street lengths are varied.
        for (int i=0;i<count;++i) {
            const double a=turn*(i+r.uniform(-.061f,.061f));
            const auto corner=h.centre+h.centreReach*(u*std::cos(a)+v*(squeeze*std::sin(a)));
            outer[i].corner=corner;
            inner[i].corner=glm::mix(h.centre,corner,scale);
        }
        for (int i=0;i<count;++i) {
            const auto a=outer[i].corner,b=outer[(i+1)%count].corner;
            // Direct the radial streets squarely into the crossing, a
            // little off centre when the two neighbouring sides differ.
            const auto t=std::clamp(glm::dot(h.centre-a,b-a)/glm::dot(b-a,b-a),.41,.59);
            outer[i].gate=glm::mix(a,b,t);
            inner[i].gate=glm::mix(h.centre,outer[i].gate,scale);
        }
    }

    template<class Visit>
    bool eachStreet(Visit visit) const {
        for (int i=0;i<count;++i) {
            const int j=(i+1)%count;
            if (!visit(outer[i].corner,outer[i].gate,outer[j].corner,true)) return false;
            if (!visit(inner[i].corner,inner[i].gate,inner[j].corner,false)) return false;
            if (!visit(outer[i].gate,(outer[i].gate+inner[i].gate)*.5,inner[i].gate,false)) return false;
        }
        return true;
    }

    static constexpr double width=7.2,sidewalk=2.2;
    static constexpr double corridor=width*.5+sidewalk;
};

} // namespace town::blocks
