// Pedestrians round the player (pure): up to kWalkers crowd::Walker, each one of the people's
// variants (people.hpp; never variant 0, the player's) animated by its own anim::Animator. Spawned on
// walkways over loaded colliders kSpawnNear..kSpawnFar from the player, removed past kDespawn.
// They stand on the colliders' ground (a ray down) and treat a step of more than 0.6 m (a
// building) as blocked.
#pragma once

#include "anim/animator.hpp"
#include "crowd/walker.hpp"
#include "physics.hpp"
#include "traffic/lanes.hpp"
#include "traffic/obstacle.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace crowd {

class Crowd {
public:
    static constexpr int kWalkers = 40;
    static constexpr float kSpawnNear = 35.0f, kSpawnFar = 110.0f, kDespawn = 140.0f;

    Crowd(const std::vector<anim::Rig>& variants, phys::World& world, std::uint64_t seed)
        : variants_(variants), world_(world), seed_(seed) {}

    void setWalks(std::shared_ptr<const traffic::Lanes> walks) { walks_ = std::move(walks); }
    bool ready() const { return walks_ != nullptr; }

    // aim: unit xz the player aims along, zero when not aiming.
    void update(glm::vec3 player, glm::vec2 aim, const std::function<bool(glm::dvec2)>& loaded,
                const std::vector<traffic::Obstacle>& cars, float dt);
    // Appends each walker's variant, feet and joint matrices (Animator::joints() each, the
    // item hidden).
    void draws(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints) const;

    // Appends the walkers still on their feet (Down ones too: cars stop short of them).
    void obstacles(std::vector<traffic::Obstacle>& out) const;
    int count() const { return int(people_.size()); }
    const traffic::Lanes* walks() const { return walks_.get(); }
    const Walker& walker(int i) const { return people_[std::size_t(i)].walker; }

private:
    struct Person {
        Walker walker;
        anim::Animator animator;
        float y;
        int variant;
    };
    void spawn(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded);

    const std::vector<anim::Rig>& variants_;
    phys::World& world_;
    std::uint64_t seed_;
    std::shared_ptr<const traffic::Lanes> walks_;
    std::vector<Person> people_;
    std::uint64_t spawned_ = 0;
};

}  // namespace crowd
