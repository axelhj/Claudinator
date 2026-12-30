#pragma once

#include "camera.hpp"
#include "renderer.hpp"

// A screen-space reflection can only find structures that are also in
// the view. Offshore and at altitude keep the sky reflection alone.
inline float coastReflectionWeight(double altitude,double coastDistance) {
    return float((1.-glm::smoothstep(80.,225.,altitude))*
                 (1.-glm::smoothstep(420.,950.,std::abs(coastDistance))));
}

inline float coastReflectionWeight(const Camera& camera,unsigned flags) {
    const auto p=camera.precisePosition();
    if (!camera.ground || (flags&Renderer::kNoCoastReflection) || p.y>225. || p.y<-.5) return 0.f;
    return coastReflectionWeight(p.y,camera.ground->shore({p.x,p.z}));
}
