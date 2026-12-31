#pragma once

#include "damage.hpp"
#include "fx/flame_jet.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace fire {

inline constexpr float kDenseCrownFraction=.52f;

struct TreeFlame {
    glm::dvec3 ray;
    double reach, length;
    bool jet() const { return length>1.e-6; }

    double width(double distance) const {
        return jet() ? std::max(reach,.5*fx::flameDiameter(float(distance)-.6f)) : reach;
    }

    std::optional<glm::vec3> contact(glm::dvec3 origin,const Trunk& tree) const {
        const double flat=ray.x*ray.x+ray.z*ray.z;
        const double closest=-(origin.x*ray.x+origin.z*ray.z)/std::max(1.e-10,flat);
        const auto sample=[&](double low,double high,double radius,double t)->std::optional<glm::vec3> {
            const auto q=origin+ray*t;
            const auto y=std::clamp(q.y,low,high);
            const auto r=width(t*length);
            const double rr=q.x*q.x+q.z*q.z;
            if (rr>(radius+r)*(radius+r) || std::abs(y-q.y)>r) return {};
            if (!jet()) return glm::vec3(0.f);
            const double radial=std::sqrt(rr);
            glm::dvec2 normal(q.x,q.z);
            if (radial<.001) normal=flat>1.e-8 ? glm::dvec2(-ray.x,-ray.z) : glm::dvec2(1.,0.);
            const auto side=glm::normalize(normal)*std::min(radius,std::max(radial,double(tree.radius)));
            const glm::dvec3 point(side.x,y,side.y);
            // The jet widens across its path, but the first solid ray hit
            // still clips it lengthwise. Leave 3 cm for collider rounding.
            const auto along=glm::dot(point-origin,ray)/length;
            if (along<-.03 || along>length+.03) return {};
            return glm::vec3(point);
        };
        const auto cylinder=[&](double low,double high,double radius)->std::optional<glm::vec3> {
            // Prefer a direct hit. If the centreline clears a cap, clip
            // against both the constant and the widening jet envelopes.
            double from=0.,to=1.;
            if (std::abs(ray.y)>1.e-9) {
                const double a=(low-origin.y)/ray.y,b=(high-origin.y)/ray.y;
                from=std::clamp(std::min(a,b),0.,1.);
                to=std::clamp(std::max(a,b),0.,1.);
            }
            if (auto hit=sample(low,high,radius,std::clamp(closest,from,to))) return hit;
            if (!jet()) return {};
            const auto envelope=[&](double start,double growth)->std::optional<glm::vec3> {
                double lo=0.,hi=1.;
                const auto clip=[&](double slope,double limit) {
                    if (slope>0.) hi=std::min(hi,limit/slope);
                    else if (slope<0.) lo=std::max(lo,limit/slope);
                    else if (limit<0.) return false;
                    return lo<=hi;
                };
                if (!clip(ray.y-growth,high+start-origin.y) ||
                    !clip(-ray.y-growth,origin.y-low+start)) return {};
                // Minimise horizontal distance squared minus the squared
                // expanded radius over the remaining part of the jet.
                const double a=flat-growth*growth;
                const double b=(radius+start)*growth-origin.x*ray.x-origin.z*ray.z;
                const double t=a>0. ? std::clamp(b/a,lo,hi) : a*(lo+hi)<2.*b ? hi : lo;
                return sample(low,high,radius,t);
            };
            if (auto hit=envelope(reach,0.)) return hit;
            const double start=.5*fx::flameDiameter(-.6f);
            return envelope(start,width(length)-start);
        };
        if (auto bark=cylinder(0.,tree.height,tree.radius)) return bark;
        const auto crown=tree.crown>0.f ? tree.crown/(jet() ? kDenseCrownFraction : 1.f) : 4.f*tree.radius;
        return cylinder(.84*tree.height,tree.tip(),crown);
    }
};

}
