                                                                                         
                                                                                           
                                                                                      
                                                                                           
                                                                                     
                                                                       
#pragma once

#include "black_ice.hpp"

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
                                                                                                
                                                                                             
                     
inline constexpr JPH::ObjectLayer kStatic = 0, kMoving = 1, kPeople = 2, kWheel = 3, kLimb = 4, kPlayer = 5, kHedge = 6, kCount = 7;
}

                                                                      
namespace tag {
inline constexpr std::uint64_t kCar = 1ull << 56, kPerson = 2ull << 56, kLimb = 3ull << 56;
inline constexpr std::uint64_t kAircraft = 4ull << 56, kPost = 7ull << 56;
inline constexpr std::uint64_t kMilitary = 5ull << 56, kFence = 6ull << 56;
inline constexpr std::uint64_t kPatrol = 1ull << 54;
inline constexpr std::uint64_t kFootTroop = 1ull << 55; // qualifier above the 32-bit unit key
inline constexpr std::uint64_t kKind = 0xFFull << 56;
}                  

inline JPH::Vec3 toJolt(glm::vec3 v) { return {v.x, v.y, v.z}; }
inline glm::vec3 toGlm(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
inline glm::vec3 toGlm(JPH::DVec3Arg v) { return {float(v.GetX()), float(v.GetY()), float(v.GetZ())}; }
inline JPH::RVec3 toJoltPos(glm::dvec3 v) { return {v.x, v.y, v.z}; }
inline glm::dvec3 fromJoltPos(JPH::RVec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }

struct Crash {
    JPH::BodyID a, b;                                    
    glm::vec3 normal;                     
    float speed;                             
};

class World {
public:
    static constexpr float kCrashSpeed = 5.0f;                                             
    static constexpr float kStep = 1.0f / 60.0f;
    static constexpr int kMaxSteps = 4;                                             
                                                                                   
    static constexpr float kGroundFriction = 0.8f;

    BlackIce ice;

    World();
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

                                                                         
    void relocate(JPH::BodyID body, glm::dvec3 at, float yaw, glm::vec3 velocity = {}, float pitch = 0.f);
    int due(float dt);
                                                                                         
    float alpha() const { return clock_ / kStep; }
    float postStrike(JPH::BodyID craft) const;
    void step();              

                                                                                 
    std::vector<JPH::BodyID> addStatic(const gen::CellColliders& c, std::vector<std::vector<JPH::BodyID>>* buildings = nullptr);
    void remove(const std::vector<JPH::BodyID>& ids);

                                                                                                
                                                                                            
                                               
    float sphereCast(glm::dvec3 from, glm::vec3 dir, float maxDist, float radius, bool cars = false,
                     JPH::BodyID ignore = {}) const;
                                                                                               
    float groundBelow(double x, double z, float yTop, float yBottom) const;

                                       
    std::vector<Crash> takeCrashes();
    struct TroopHit { JPH::BodyID car; std::uint32_t key; };
    std::vector<TroopHit> takeTroopHits();
    std::uint64_t userData(JPH::BodyID id) const;
                                                                                          
    bool castRay(glm::vec3 from, glm::vec3 dir, float maxDist, JPH::BodyID& body, glm::vec3& point) const;
    bool sweepRound(glm::dvec3 from, glm::dvec3 to, JPH::BodyID ignore,
                    JPH::BodyID& body, glm::dvec3& point) const;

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

}                   
