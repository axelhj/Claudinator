// Loose fence panels (pure, Jolt): each cut-out panel of a cell near the player is a thin
// dynamic board, asleep where the fence stands until something hits it (a car, the player, a
// body), then it falls like a ragdoll. Knocked panels are drawn on their own (Renderer::
// setFences) and cut out of the cell mesh where they stood (holes).
#pragma once

#include "fence_draw.hpp"
#include "gen/fence.hpp"
#include "grid.hpp"
#include "physics.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace phys {

class Fences {
public:
    static constexpr float kMass = 20.0f;      // kg
    static constexpr float kDrawRange = 150.0f;  // m: knocked panels drawn (and holes cut) within

    explicit Fences(World& world) : world_(world) {}
    ~Fences();
    Fences(const Fences&) = delete;
    Fences& operator=(const Fences&) = delete;

    void add(grid::CellCoord cell, const std::vector<gen::FencePanel>& panels);
    void remove(grid::CellCoord cell);
    // Marks panels near `focus` that have moved as knocked (once a frame).
    void update(glm::vec3 focus);
    void draws(glm::vec3 focus, std::vector<FenceDraw>& out, std::vector<FenceHole>& holes) const;
    std::size_t count() const;
    // Where panels were knocked since the last call.
    std::vector<glm::vec3> takeKnocks() { return std::exchange(knocks_, {}); }

private:
    struct Panel {
        gen::FencePanel spec;  // world xz (relative to nothing: cell origin added)
        JPH::BodyID body;
        glm::vec3 rest{0.0f};  // centre where it stands
        bool knocked = false;
    };
    World& world_;
    std::unordered_map<std::uint64_t, std::vector<Panel>> cells_;
    std::vector<glm::vec3> knocks_;
};

}  // namespace phys
