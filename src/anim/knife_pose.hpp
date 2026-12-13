                                                                         
#pragma once
#include <glm/glm.hpp>
namespace anim {
struct KnifePose { glm::vec3 offset{0}; float pitch = 0, roll = 0; };
inline KnifePose knifePose(float phase) {
    const glm::vec3 ready(.08f, .18f, .02f), finish(-.13f, -.10f, -.12f);
    const auto ease = [](float t) { return glm::smoothstep(0.0f, 1.0f, t); };
    if (phase < .2f) {
        const float t = ease(phase / .2f);
        return {ready * t, -.35f * t, -.35f * t};
    }
    if (phase < .55f) {
        const float t = ease((phase - .2f) / .35f);
        return {glm::mix(ready, finish, t), glm::mix(-.35f, .65f, t), glm::mix(-.35f, .45f, t)};
    }
    const float t = 1 - ease((phase - .55f) / .45f);
    return {finish * t, .65f * t, .45f * t};
}
}                   
