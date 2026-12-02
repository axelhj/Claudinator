// The Jolt physics world (pure, no GL): object layers for static scenery, moving things,
// people (capsules and ragdolls) and car wheels (whose casts ignore people, so cars do not
// climb them), a fixed 60 Hz step, the static colliders of the cells round the player
// (gen/colliders.hpp: one triangle-mesh body per cell, one box body per building), and the
// crashes of the last steps (a car meeting a car or scenery fast). Jolt stores world
// positions in doubles and velocities and cell-local meshes in floats.
#pragma once

#include "gen/colliders.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace phys {

namespace layers {
// kMoving: cars; kPeople: pedestrians' kinematic capsules (only the player and rays meet them);
// kWheel: car wheel casts (not people or limbs); kLimb: ragdoll parts; kPlayer: the player's
// character queries.
inline constexpr JPH::ObjectLayer kStatic = 0, kMoving = 1, kPeople = 2, kWheel = 3, kLimb = 4, kPlayer = 5, kCount = 6;
}

// Body user data: what a body is (the top byte) and whose (the rest).
namespace tag {
inline constexpr std::uint64_t kCar = 1ull << 56, kPerson = 2ull << 56, kLimb = 3ull << 56;
inline constexpr std::uint64_t kKind = 0xFFull << 56;
}  // namespace tag

inline JPH::Vec3 toJolt(glm::vec3 v) { return {v.x, v.y, v.z}; }
inline glm::vec3 toGlm(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
inline glm::vec3 toGlm(JPH::DVec3Arg v) { return {float(v.GetX()), float(v.GetY()), float(v.GetZ())}; }
inline JPH::RVec3 toJoltPos(glm::dvec3 v) { return {v.x, v.y, v.z}; }
inline glm::dvec3 fromJoltPos(JPH::RVec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }

struct Crash {
    JPH::BodyID a, b;   // a is a car; b a car or scenery
    glm::vec3 normal;   // from a toward b
    float speed;        // closing speed, m/s
};

class World {
public:
    static constexpr float kCrashSpeed = 5.0f;  // m/s closing speed that counts as a crash
    static constexpr float kStep = 1.0f / 60.0f;
    static constexpr int kMaxSteps = 4;  // per frame; a slower frame drops the rest
    // Static scenery (Jolt's default is 0.2; tyres grip with sqrt(tyre x ground)).
    static constexpr float kGroundFriction = 0.8f;

    World();
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // Adds dt to the clock and returns how many fixed steps are due now.
    int due(float dt);
    // How far the clock is into the next step, in [0, 1): for interpolating drawn poses.
    float alpha() const { return clock_ / kStep; }
    void step();  // one kStep

    // Static bodies for one cell's colliders, placed at the cell's world origin.
    std::vector<JPH::BodyID> addStatic(const gen::CellColliders& c, std::vector<JPH::BodyID>* buildings = nullptr);
    void remove(const std::vector<JPH::BodyID>& ids);

    // Distance a sphere of `radius` moves from `from` along unit `dir` before it touches static
    // scenery (and, with `cars`, moving bodies but `ignore`: the follow camera keeps out of
    // cars); maxDist if nothing is in the way.
    float sphereCast(glm::dvec3 from, glm::vec3 dir, float maxDist, float radius, bool cars = false,
                     JPH::BodyID ignore = {}) const;
    // Height of the first static surface below (x, yTop, z), down to yBottom; yBottom if none.
    float groundBelow(double x, double z, float yTop, float yBottom) const;

    // The crashes since the last call.
    std::vector<Crash> takeCrashes();
    std::uint64_t userData(JPH::BodyID id) const;
    // The first body along the ray from `from` (any layer), its hit point; false if none.
    bool castRay(glm::vec3 from, glm::vec3 dir, float maxDist, JPH::BodyID& body, glm::vec3& point) const;

    JPH::PhysicsSystem& system() { return *system_; }
    JPH::BodyInterface& bodies() { return system_->GetBodyInterface(); }
    JPH::TempAllocator& temp() { return *temp_; }

private:
    struct Layers;
    struct Crashes;
    std::unique_ptr<Layers> layers_;
    std::unique_ptr<Crashes> crashes_;
    std::unique_ptr<JPH::TempAllocatorImpl> temp_;
    std::unique_ptr<JPH::JobSystemThreadPool> jobs_;
    std::unique_ptr<JPH::PhysicsSystem> system_;
    float clock_ = 0.0f;
};

}  // namespace phys
