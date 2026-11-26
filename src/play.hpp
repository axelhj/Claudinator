// Third-person play (pure, no GL): the physics world, the colliders of the cells round the
// player (generated on a worker thread, added when done, dropped two cells away), the player's
// capsule and the follow camera. Tab in the app switches between this and the free-fly camera.
#pragma once

#include "camera.hpp"
#include "follow_camera.hpp"
#include "physics.hpp"
#include "plan.hpp"
#include "player.hpp"
#include "workers.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

class Play {
public:
    static constexpr int kColliderRing = 1;  // cells each side of the player's cell
    static constexpr int kDropRing = 2;      // colliders further away are removed

    explicit Play(const town::Plan& plan);
    ~Play();

    // Puts the player on the ground at world xz facing `yaw` once its colliders are in.
    void spawn(glm::dvec2 xz, float yaw);
    // Streams colliders, steps the physics, moves the player and sets `camera` to follow.
    // look = mouse pixels this frame.
    void update(const phys::PlayerInput& in, glm::vec2 look, float dt, Camera& camera);

    bool spawned() const { return player_ != nullptr; }
    // Spawned, standing, and no colliders on the way (shots wait for it).
    bool settled() const;
    glm::vec3 drawnFeet() const;
    float yaw() const { return player_ ? player_->yaw() : 0.0f; }
    std::size_t colliderCells() const { return cells_.size(); }
    phys::World& world() { return world_; }

private:
    struct Cell {
        grid::CellCoord cell;
        bool loaded = false;
        std::vector<JPH::BodyID> bodies;
    };
    void streamColliders(glm::dvec2 at);
    bool loaded(glm::dvec2 at) const;

    const town::Plan& plan_;
    phys::World world_;
    std::unique_ptr<phys::Player> player_;
    FollowCamera follow_;
    bool spawnPending_ = false;
    glm::dvec2 spawnAt_{0.0};
    float spawnYaw_ = 0.0f;
    int settledSteps_ = 0;
    std::unordered_map<std::uint64_t, Cell> cells_;
    std::mutex doneMutex_;
    std::vector<gen::CellColliders> done_;  // written by the worker under doneMutex_
    Workers workers_{1};  // last: its thread stops before the members it writes are freed
};
