#pragma once

#include "fx/particles.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace fx {

inline float volumeHeight(const Particle& p) {
    const float r=.5f*p.size;
    switch (p.kind) {
    case Kind::Plume: case Kind::Smoke: return r;
    case Kind::TyreSmoke: return .74f*r;
    case Kind::Powder: return .94f*r;
    case Kind::Sawdust: return .68f*r;
    case Kind::Dust:
        if (p.shade<=1.5f) return .68f*r;
        return std::min(.62f*r,glm::mix(std::clamp(.46f*r,4.5f,17.4f),2.1f,glm::smoothstep(.42f,1.f,p.fade())));
    default: return 0.f;
    }
}

// Rows of the camera-relative projection. For each axis, the two image
// limits are slopes of planes through the eye tangent to the ellipsoid.
struct VolumeView {
    glm::dvec3 x,y,w;
    double near,far;

    VolumeView(glm::mat4 clip,double front,double back):near(front),far(back) {
        const auto rows=glm::transpose(clip);
        x=rows[0]; y=rows[1]; w=rows[3];
    }

    std::optional<glm::vec4> bounds(glm::dvec3 centre,glm::dvec3 radii) const {
        const double depth=glm::dot(w,centre);
        const auto z=w*radii;
        const double span=glm::length(z);
        if (depth+span<=near || depth-span>=far) return {};
        const auto limits=[&](glm::dvec3 row) {
            const double c=glm::dot(row,centre);
            const auto v=row*radii;
            if (depth-span<=near) {
                // A tangent may pass behind the eye. Bound the visible
                // portion with the clipped view-space box instead.
                const double r=glm::length(v);
                return glm::dvec2((c-r)/(c<r ? near : depth+span),
                                  (c+r)/(c>-r ? near : depth+span));
            }
            const double a=depth*depth-glm::dot(z,z);
            const double b=c*depth-glm::dot(v,z);
            const double d=std::sqrt(std::max(0.,b*b-a*(c*c-glm::dot(v,v))));
            return glm::dvec2((b-d)/a,(b+d)/a);
        };
        const auto u=limits(x),v=limits(y);
        const auto rect=glm::clamp(glm::vec4(u.x,v.x,u.y,v.y),-1.f,1.f);
        if (rect.x>=rect.z || rect.y>=rect.w) return {};
        return rect;
    }
};

}
