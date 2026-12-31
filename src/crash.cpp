#include "crash.hpp"

#include <algorithm>
#include <iterator>

namespace phys {

void CrashKicks::apply(World& world, float dt) {
    clock_ += dt;
    std::erase_if(kicked_, [&](const auto& e) { return clock_ - e.second > 5.0f; });
    last_ = world.takeCrashes();
    for (const Crash& c : last_) {
        kick(world, c.a, c.normal, c.speed);
        if ((world.userData(c.b) & tag::kKind) == tag::kCar) kick(world, c.b, -c.normal, c.speed);
    }
}

                                                                                          
                                                                                          
                                                                                              
void CrashKicks::kick(World& world, JPH::BodyID id, glm::vec3 normal, float speed) {
    const auto it = kicked_.find(id.GetIndexAndSequenceNumber());
    if (it != kicked_.end() && clock_ - it->second < kCooldown) return;
    kicked_[id.GetIndexAndSequenceNumber()] = clock_;
    ++kicks_;
    const float s = std::min(speed, 30.0f);
    glm::vec3 n(normal.x, 0.0f, normal.z);
    glm::vec3 side(0.0f);
    if (glm::length(n) > 0.1f) n = glm::normalize(n), side = glm::cross(n, glm::vec3(0, 1, 0));
    const glm::vec3 dv = glm::vec3(0, 1, 0) * (0.8f + 0.11f * s) + side * (0.06f * s);
    const glm::vec3 roll = glm::cross(glm::vec3(0, 1, 0), n) * (0.2f * std::max(s - 12.0f, 0.0f));
    const glm::vec3 spin = n * (0.05f * s) + glm::vec3(0, 1, 0) * (0.04f * s) + roll;
    world.bodies().AddLinearAndAngularVelocity(id, toJolt(dv), toJolt(spin));
}

}                   
