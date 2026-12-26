#pragma once

#include "camera.hpp"
#include "cull.hpp"

                                                                           
class SpawnView {
public:
    enum class Mode { Gameplay, Arrival, DebugFlight };

    SpawnView(const Camera& camera, float aspect, Mode mode = Mode::Gameplay)
        : mode_(mode), eye_(camera.pos), view_(cull::frustum(camera.proj(aspect) * camera.viewRotation())) {}

    bool debugFlight() const { return mode_ == Mode::DebugFlight; }
    bool unrestricted() const { return mode_ != Mode::Gameplay; }
    glm::vec3 eye() const { return eye_; }

    bool hidden(glm::vec3 feet, float radius) const {
        const glm::vec3 p = feet - eye_;
        const glm::vec3 margin(radius + 2.0f, radius + 1.0f, radius + 2.0f);
        return !cull::visible(view_, {p - margin, p + margin});
    }

private:
    Mode mode_;
    glm::vec3 eye_;
    cull::Frustum view_;
};
