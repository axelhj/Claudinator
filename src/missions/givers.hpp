// The mission givers (pure): a person in the series' look (People::giver) standing at each
// open start within kRange of the player, on the sidewalk, idle, facing the road. Only while
// no run is active.
#pragma once

#include "anim/animator.hpp"
#include "missions/director.hpp"
#include "people.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace missions {

class Givers {
public:
    static constexpr double kRange = 150.0;  // m from the player a giver stands

    explicit Givers(const People& people) : people_(people) {}

    void update(const Director& d, const town::Plan& plan, glm::dvec2 player, float dt);
    // The mission of the giver nearest `p` within `reach`; -1 if none.
    int near(glm::dvec2 p, double reach) const;
    // Where giver `id` stands (feet) and faces; false if not standing.
    bool where(int id, glm::dvec3& feet, float& yaw) const;
    // Appends the givers to draw (Renderer::setCharacters).
    void draws(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints) const;
    std::size_t count() const { return givers_.size(); }

private:
    struct Giver {
        int id;
        int variant;
        glm::dvec3 feet;
        float yaw;
        anim::Animator animator;
    };
    const People& people_;
    std::vector<Giver> givers_;
};

}  // namespace missions
