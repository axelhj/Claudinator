#pragma once

#include "gen/plants.hpp"
#include "rng.hpp"
#include <algorithm>

namespace gen {

// Amber litter persists under dry tufts and beyond the card fade.
inline glm::vec3 grassLitter(float dry) {
    return glm::mix(glm::vec3(1.f), glm::vec3(1.70f, .94f, .82f), glm::smoothstep(.48f, .93f, dry));
}

enum class GrassStyle { Pitch, Park, Tall, Dry, Medium };

inline GrassStyle grassStyle(bool pitch, bool park, bool managed, float dry, float damp) {
    if (pitch) return GrassStyle::Pitch;
    if (park) return GrassStyle::Park;
    if (dry > .70f) return GrassStyle::Dry;
    if (!managed && (dry < .25f || damp > .5f)) return GrassStyle::Tall;
    return GrassStyle::Medium;
}

inline float grassCoverage(GrassStyle style, float growth, bool continuous = false) {
    if (style == GrassStyle::Pitch) return .98f;
    const float base = style == GrassStyle::Tall ? .96f : style == GrassStyle::Dry ? .89f : .93f;
    // The dry-grass palette carries patchiness across an open meadow.
    // Keep roots dense there, but preserve worn tracks and roadsides.
    return std::clamp(base + .7f * growth, continuous ? .95f : .70f, .99f);
}

inline Plant grassPlant(GrassStyle style, Rng& r, glm::vec3 p, float clump, bool lightStripe = false) {
    float height = 1.f;
    glm::vec3 tint(1.f);
    switch (style) {
        case GrassStyle::Pitch:
            height = r.uniform(.14f, .19f);
            tint = glm::vec3(.62f, 1.04f, .77f) * (lightStripe ? 1.12f : .93f);
            break;
        case GrassStyle::Park:
            height = r.uniform(.53f, 1.12f) * (1.f + .94f * clump) + (r.chance(.12f) ? .6f : 0.f);
            tint = glm::mix(glm::vec3(.64f, .94f, .67f), glm::vec3(1.16f, 1.14f, .77f), r.uniform());
            break;
        case GrassStyle::Tall:
            height = r.uniform(1.72f, 2.67f) * (1.f + .35f * clump);
            tint = glm::vec3(.76f, 1.02f, .67f);
            break;
        case GrassStyle::Dry:
            height = r.uniform(.76f, 1.58f);
            tint = glm::vec3(1.66f, 1.07f, .81f);
            break;
        case GrassStyle::Medium:
            height = r.uniform(.81f, 1.19f);
            tint = glm::vec3(.97f, 1.05f, .79f);
            break;
    }
    return {r.chance(.5f) ? Model::GrassA : Model::GrassB, p, r.uniform(0.f, 6.2831853f),
            height, tint * r.uniform(.9f, 1.1f)};
}

} // namespace gen
