#pragma once

#include "anim/human.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace gen::car_detail {

// The same rigid transforms apply before skinning and to the boarding clip's
// skin matrices. Compress the seat cushion a little, then recline from the hips.
// The legs stay on the pedals and the head still faces the road.
inline void fitDriver(std::vector<glm::mat4>& pose, glm::vec3 hip, glm::vec3 head, float shortage) {
    if (shortage <= 0.f) return;
    using namespace anim::bone;
    const auto spine = head - hip;
    // While climbing in, a forward-leaning driver is still crouching.
    const float drop = std::clamp(shortage - .045f, 0.f, .115f) * glm::smoothstep(0.f, .03f, spine.z);
    const float sink = shortage - drop;
    for (auto& m : pose) m[3].y -= sink;
    if (drop <= 0.f) return;

    // Solve the vertical drop at the head joint, keeping its distance from
    // the hip fixed. The driver looks down local -Z.
    const float height = spine.y - drop;
    const float back = std::sqrt(std::max(0.f, spine.y*spine.y + spine.z*spine.z - height*height));
    const float angle = std::atan2(back, height) - std::atan2(spine.z, spine.y);
    hip.y -= sink;
    auto lean = glm::rotate(glm::mat4(1.f), angle, {1,0,0});
    lean[3] = glm::vec4(hip - glm::mat3(lean)*hip, 1.f);
    for (int i = Spine; i <= HandR; ++i)
        if (i != Head) pose[i] = lean * pose[i];
    for (int i : {Head, Jaw}) pose[i][3] += glm::vec4(0.f, -drop, back - spine.z, 0.f);
}

// A bucket seat can be closer to the floor than the default seated pose.
// Pivot each leg up as a unit so the heels cannot poke through the chassis.
// The open golf cart's tall bench also requires reaching down to its pedals.
inline void fitLegs(std::vector<glm::mat4>& nodes, float floor, bool reachDown=false) {
    for (int thigh : {anim::bone::UpperLegL, anim::bone::UpperLegR}) {
        const glm::vec3 hip(nodes[thigh][3]), ankle(nodes[thigh+2][3]);
        const float rise = floor + .12f - ankle.y;
        if (rise <= 0.f && !reachDown) continue;
        const float pitch = std::atan2(rise, hip.z - ankle.z);
        auto lift = glm::rotate(glm::mat4(1.f), pitch, {1,0,0});
        lift[3] = glm::vec4(hip - glm::mat3(lift)*hip, 1.f);
        for (int i = thigh; i <= thigh + 2; ++i) nodes[i] = lift * nodes[i];
    }
}

} // namespace gen::car_detail
