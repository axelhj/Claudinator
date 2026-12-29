#pragma once

#include <glm/glm.hpp>

#include <algorithm>

namespace lobby {

// Keep this band in world metres, independent of resolution and streamed LOD.
inline float range(float speed) {
    return glm::mix(32.f, 18.f, glm::smoothstep(3.f, 19.f, speed));
}

inline float visibility(float distance, float height, float reach) {
    const float ground = glm::smoothstep(-1.f, .5f, height) * (1.f - glm::smoothstep(5.f, 9.f, height));
    return ground * (1.f - glm::smoothstep(.3f * reach, reach, distance));
}

// Only one preview mesh is resident. Close the glass before replacing it,
// even if streaming delivers the next building right beside the camera.
inline float advance(float current, float target, float seconds) {
    const float dt = std::clamp(seconds, 0.f, .05f);
    return current + std::clamp(target - current, -dt / .32f, dt / .5f);
}

}
