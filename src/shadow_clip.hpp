#pragma once

#include "cull.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace cull {

// A caster must lie on a ray from the visible slice towards the light.
// Keep the existing scissor and depth planes, then drop the empty corners
// of that box using the faces and silhouette edges of the slice.
struct ShadowVolume {
    Frustum box;
    std::array<glm::vec4,18> sides;
    unsigned count=0;

    ShadowVolume(Frustum bounds,const std::array<glm::vec3,8>& slice,glm::vec3 light,float far,float texel,
                 bool enabled=true,float terrainMargin=64.f)
        : box(bounds) {
        if (!enabled) return;
        glm::vec3 centre(0);
        for (auto v:slice) centre+=v*.125f;

        // Sample::stale permits 1.5% corner motion. Allow the filter taps,
        // normal bias and receiver displacement in terrain_shadows.glsl.
        const float slack=.015f*far+5.f*texel+.15f;
        const auto add=[&](glm::vec3 axis,glm::vec3 point) {
            const float length=glm::length(axis);
            if (length<1.e-5f) return;
            axis/=length;
            if (glm::dot(axis,centre-point)<0.f) axis=-axis;
            if (glm::dot(axis,light)<-1.e-5f) return;
            float limit=glm::dot(point,axis);
            for (auto vertex:slice) limit=std::min(limit,glm::dot(vertex,axis));
            if (glm::dot(point,axis)-limit>.02f) return;
            for (unsigned i=0;i<count;++i)
                if (glm::dot(glm::vec3(sides[i]),axis)>.99999f) return;
            sides[count++]={axis,slack+terrainMargin*std::abs(axis.y)-limit};
        };
        // Corner indices use one bit each for vertical, horizontal and depth.
        for (unsigned bit:{1u,2u,4u}) {
            const unsigned a=bit==1 ? 2 : 1, b=7^bit^a;
            for (unsigned i:{0u,bit})
                add(glm::cross(slice[i^a]-slice[i],slice[i^b]-slice[i]),slice[i]);
            for (unsigned i=0;i<8;++i) if (!(i&bit))
                add(glm::cross(slice[i|bit]-slice[i],light),slice[i]);
        }
    }
};

// Parked instances in shadow.vert unpack pitch and roll as well as yaw.
// A sphere at each origin encloses the whole mesh under any rotation.
inline Aabb parkedShadowBounds(const Aabb& mesh,glm::vec3 lo,glm::vec3 hi) {
    const float radius=glm::length(glm::max(glm::abs(mesh.min),glm::abs(mesh.max)))+.05f;
    return {lo-radius,hi+radius};
}

// The projected planes require static caster bounds. Keep the original
// light box for terrain in transition and for instances deformed on the GPU.
inline bool visible(const ShadowVolume& volume,const Aabb& b,bool deforming=false) {
    if (!visible(volume.box,b)) return false;
    if (deforming) return true;
    for (unsigned i=0;i<volume.count;++i) {
        const auto p=volume.sides[i];
        const glm::vec3 extreme{p.x>0 ? b.max.x : b.min.x, p.y>0 ? b.max.y : b.min.y, p.z>0 ? b.max.z : b.min.z};
        if (glm::dot(glm::vec3(p),extreme)+p.w<0.f) return false;
    }
    return true;
}

}
