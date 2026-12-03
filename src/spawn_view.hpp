#pragma once

#include "camera.hpp"
#include "cull.hpp"

// Test the whole actor, with room to move before its next simulation step.
class SpawnView {
public:
    SpawnView(const Camera& camera, float aspect)
        : eye_(camera.pos), view_(cull::frustum(camera.proj(aspect) * camera.viewRotation())) {}

    bool hidden(glm::vec3 feet, float radius) const {
        const glm::vec3 p = feet - eye_;
        const glm::vec3 margin(radius + 2.0f, radius + 1.0f, radius + 2.0f);
        return !cull::visible(view_, {p - margin, p + margin});
    }

private:
    glm::vec3 eye_;
    cull::Frustum view_;
};
