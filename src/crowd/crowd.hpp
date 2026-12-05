// Pedestrians round the player (pure, Jolt): up to target(busy) crowd::Walker (how busy the
// place round the player is: setBusy, crowd::footfall), each one of the
// people's variants (people.hpp; never variant 0, the player's) animated by its own
// anim::Animator. Spawned on walkways over loaded colliders kSpawnNear..kSpawnFar from the
// player, removed past kDespawn. They stand on the colliders' ground (a ray down) and treat a
// step of more than 0.6 m (a building) as blocked.
// Bodies: a kinematic capsule each (the player bumps into it, cars hit it), people shove each
// other and the player aside; a sprinting player knocks them over. Knocked over (a car, a
// shot, a sprinter) the body becomes a phys::Ragdoll until it lies still, then gets up from
// there (on its back or crawling up from its front) and carries on.
#pragma once

#include "anim/animator.hpp"
#include "crowd/walker.hpp"
#include "fx/particles.hpp"
#include "people.hpp"
#include "physics.hpp"
#include "ragdoll.hpp"
#include "traffic/lanes.hpp"
#include "traffic/obstacle.hpp"
#include "weapons.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

class SpawnView;
namespace traffic { class Traffic; }

namespace crowd {

class Crowd {
public:
    static constexpr int kWalkers = 40;
    static constexpr float kSpawnNear = 35.0f, kSpawnFar = 110.0f, kDespawn = 140.0f;
    static constexpr float kRadius = 0.25f;           // capsule
    static constexpr float kKnockSpeed = 6.0f;        // m/s a sprinting player knocks people over at

    Crowd(const People& variants, phys::World& world, std::uint64_t seed) : variants_(variants), world_(world), seed_(seed) {}
    // How busy a place is (0 empty .. 1 downtown, more by a square): the crowd round the player
    // is target() of the average round them, and a walker appears at a spot with that chance.
    void setBusy(std::function<float(glm::dvec2)> busy) { busy_ = std::move(busy); }
    static int target(float busy) { return std::clamp(int(std::lround(float(kWalkers) * busy)), 1, kWalkers); }
    ~Crowd();
    Crowd(const Crowd&) = delete;
    Crowd& operator=(const Crowd&) = delete;

    void setWalks(std::shared_ptr<const traffic::Lanes> walks) { walks_ = std::move(walks); }
    bool ready() const { return walks_ != nullptr; }

    // player: feet and velocity; aim: unit xz the player aims along, zero when not aiming.
    void update(glm::vec3 player, glm::vec3 playerVel, glm::vec2 aim, const std::function<bool(glm::dvec2)>& loaded,
                const std::vector<traffic::Obstacle>& cars, float dt, bool deferSpawn = false, traffic::Traffic* chase = nullptr);
    void populate(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                  const SpawnView* view, int budget);
    // A shot or blow at body `id` (a capsule or a ragdoll part): knocks the person over and
    // pushes the part hit. Bullet hits prevent recovery. False if `id` is nobody's.
    bool hit(JPH::BodyID id, glm::vec3 point, glm::vec3 impulse, bool bullet = false);
    void provoke(glm::vec3 at);
    std::vector<weapons::Fired> takeShots() { return std::exchange(shots_, {}); }
    void weaponsDraws(std::vector<weapons::Draw>& out) const;
    int hostiles() const;
    void ignite(JPH::BodyID id, glm::vec3 source);
    void blast(glm::vec3 at, float radius);
    void fires(std::vector<fx::Source>& out) const;
    // A driver out of a taken car: a new person at `feet` who walks off to the walkways.
    void stepOut(glm::vec3 feet, float yaw, int variant = -1);  // -1: any look
    // Appends each walker's variant, feet and joint matrices (Animator::joints() each, the
    // item hidden); ragdolls from their parts.
    void draws(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints) const;

    // Appends the walkers (lying ones too: cars stop short of them).
    void obstacles(std::vector<traffic::Obstacle>& out) const;
    int count() const { return int(people_.size()); }
    int ragdolls() const;
    const traffic::Lanes* walks() const { return walks_.get(); }
    const Walker& walker(int i) const { return people_[std::size_t(i)].walker; }

private:
    struct Person {
        std::shared_ptr<const traffic::Lanes> graph;
        Walker walker;
        anim::Animator animator;
        float y;
        int variant;
        std::uint64_t id;
        JPH::BodyID body;
        std::unique_ptr<phys::Ragdoll> doll;
        float lying = 0.0f, burning = 0.0f, burnDamage = 0.0f;
        weapons::Id weapon = weapons::Id::Count;
        float hostility = 0.0f, nextShot = 0.0f, recoil = 0.0f;
        bool tookCar = false, incapacitated = false;
        glm::vec3 blow{0.0f}, blowAt{0.0f};  // impulse to give the ragdoll when it starts
    };
    void spawn(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded, const SpawnView* view);
    void add(int lane, double s, glm::dvec2 p, float y, int variant);  // a person and its capsule
    void separate(glm::vec3 player, glm::vec3 playerVel);
    void updateHostility(Person& person, Threats& t, glm::vec3 player, float dt, traffic::Traffic* chase);
    std::vector<weapons::Fired> shots_;
    unsigned shotSerial_ = 0;
    void fall(Person& p);
    void rise(Person& p);
    void remove(Person& p);

    const People& variants_;
    phys::World& world_;
    std::uint64_t seed_;
    std::shared_ptr<const traffic::Lanes> walks_;
    std::vector<Person> people_;
    std::uint64_t spawned_ = 0;
    std::function<float(glm::dvec2)> busy_;
};

}  // namespace crowd
