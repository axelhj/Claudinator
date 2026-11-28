// Soft bushes (pure, no Jolt): a bush is not a solid post. Each is a soft ball (its radius)
// on a very soft spring anchored at its base: a car (or the player) in it pushes the ball out
// of the way, a car losing a little speed when it runs into one, and once free the ball
// springs back, wobbling. A bush is drawn leaning with its ball (Renderer::setBends).
#pragma once

#include "gen/colliders.hpp"
#include "grid.hpp"
#include "traffic/obstacle.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace phys {

// A bent bush to draw: its base (world), height and where its top is pushed to (xz, m).
struct BushBend {
    glm::dvec3 base{0.0};
    float height = 1.0f;
    glm::vec2 by{0.0f};
};

class Bushes {
public:
    static constexpr float kStiffness = 14.0f;  // 1/s²: springs back in about 1.7 s, wobbling
    static constexpr float kDamping = 2.2f;     // 1/s
    static constexpr float kMaxBend = 1.3f;     // the top's offset, times its height, at most
    static constexpr float kSlow = 0.05f;       // a car hitting one loses this much of its speed
    static constexpr float kMaxSlow = 1.2f;     // m/s at most; none under 3 m/s (walking)

    void add(grid::CellCoord cell, const std::vector<gen::ColliderPost>& bushes);
    void remove(grid::CellCoord cell);
    // Moves the balls by the pushers (boxes: cars, people) and the springs; returns, for each
    // pusher, the speed (m/s) it loses running into bushes this frame.
    std::vector<float> update(const std::vector<traffic::Obstacle>& pushers, float dt);
    // Bushes bent by more than a centimetre, nearest `focus` first, at most `max`.
    void bends(glm::vec3 focus, std::size_t max, std::vector<BushBend>& out) const;
    std::size_t count() const;

private:
    struct Bush {
        glm::vec3 base{0.0f};  // world (cell origin added)
        float radius = 0.5f, height = 1.0f;
        glm::vec2 off{0.0f}, vel{0.0f};  // the ball from its rest, and its speed
        float free = 1e9f;  // s since a pusher was last in it
        bool still() const { return off == glm::vec2(0.0f) && vel == glm::vec2(0.0f); }
    };
    std::unordered_map<std::uint64_t, std::vector<Bush>> cells_;
};

}  // namespace phys
