// Crash kicks (pure, Jolt): a car that meets another car or a wall faster than
// World::kCrashSpeed is thrown up, aside and into a spin, so even a dead straight head-on
// collision jumps instead of stopping flat. The pair goes to opposite sides (each to the side
// of its own normal), each car at most once per kCooldown.
#pragma once

#include "physics.hpp"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace phys {

class CrashKicks {
public:
    static constexpr float kCooldown = 0.6f;  // s

    // Once per frame after the steps: kicks the cars of World::takeCrashes().
    void apply(World& world, float dt);
    int kicks() const { return kicks_; }
    const std::vector<Crash>& crashes() const { return last_; }  // those of the last apply

private:
    void kick(World& world, JPH::BodyID id, glm::vec3 normal, float speed);
    std::vector<Crash> last_;
    std::unordered_map<std::uint32_t, float> kicked_;  // body index -> clock_ when kicked
    float clock_ = 0.0f;
    int kicks_ = 0;
};

}  // namespace phys
