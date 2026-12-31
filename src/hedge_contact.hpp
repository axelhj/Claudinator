#pragma once

#include <glm/glm.hpp>
#include <algorithm>

namespace phys {

// One response per body, independent of how many panels overlap at a seam.
// Keep the spring horizontal so a hedge cannot act as a ramp or a wheel support.
struct HedgeContact {
    glm::vec3 acceleration{};
    void press(glm::vec3 outward,float depth,glm::vec3 velocity,bool pedestrian=false) {
        if (depth<=0.f) return;
        outward.y=velocity.y=0.f;
        const float side=glm::length(outward);
        const float speed=glm::length(velocity);
        if (side<.15f && speed<.01f) return;
        const auto n=side>=.15f ? outward/side : -velocity/speed;
        const auto compression=std::min(depth, .65f);
        const auto closing=-glm::dot(n,velocity);
        const float spring=side>=.15f ? (pedestrian ? 21.f : 3.4f)*compression : 0.f;
        const float damping=pedestrian ? 5.f : 1.15f;
        const float push=std::clamp(spring+damping*closing,0.f,pedestrian ? 32.f : 14.f);
        if (push*push>glm::dot(acceleration,acceleration)) acceleration=n*push;
    }
};

}
