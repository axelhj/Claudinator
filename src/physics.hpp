// The Jolt physics world (pure, no GL): two object layers (static scenery, moving things), a
// fixed 60 Hz step and the static colliders of the cells round the player (gen/colliders.hpp:
// one triangle-mesh body per cell, one box body per building). Positions are world metres in
// floats, fine within the +-5 km island.
#pragma once

#include "gen/colliders.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <glm/glm.hpp>

#include <memory>
#include <vector>

namespace phys {

namespace layers {
inline constexpr JPH::ObjectLayer kStatic = 0, kMoving = 1, kCount = 2;
}

inline JPH::Vec3 toJolt(glm::vec3 v) { return {v.x, v.y, v.z}; }
inline glm::vec3 toGlm(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }

class World {
public:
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
    std::vector<JPH::BodyID> addStatic(const gen::CellColliders& c);
    void remove(const std::vector<JPH::BodyID>& ids);

    // Distance a sphere of `radius` moves from `from` along unit `dir` before it touches static
    // scenery; maxDist if nothing is in the way.
    float sphereCast(glm::vec3 from, glm::vec3 dir, float maxDist, float radius) const;
    // Height of the first static surface below (x, yTop, z), down to yBottom; yBottom if none.
    float groundBelow(float x, float z, float yTop, float yBottom) const;

    JPH::PhysicsSystem& system() { return *system_; }
    JPH::BodyInterface& bodies() { return system_->GetBodyInterface(); }
    JPH::TempAllocator& temp() { return *temp_; }

private:
    struct Layers;
    std::unique_ptr<Layers> layers_;
    std::unique_ptr<JPH::TempAllocatorImpl> temp_;
    std::unique_ptr<JPH::JobSystemThreadPool> jobs_;
    std::unique_ptr<JPH::PhysicsSystem> system_;
    float clock_ = 0.0f;
};

}  // namespace phys
