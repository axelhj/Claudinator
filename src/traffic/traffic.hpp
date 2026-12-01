// Traffic round the player (pure, Jolt): up to kCars cars (fewer away from the home town's
// centre: Lanes::carsAt), each a phys::Vehicle steered by a
// traffic::Driver. They are spawned on road lanes in cells whose colliders are in, between
// kSpawnNear and kSpawnFar from the player, and removed past kDespawn, when their ground goes,
// or when wrecked and out of the way. Each frame every car senses the road ahead along its
// route (other traffic, the player, the player's car, knocked parked cars: Obstacle), and
// junctions are held first come, first served (a car waiting too long goes anyway).
// A mission's chase (setChase) adds a black sedan that hunts the player (Driver::chase); one
// that stays within kCaughtReach for kCaughtTime has caught them. A lost chaser is replaced
// after kChaserRespawn. About one car in kTaxiShare is a taxi. Any car slower than kJackSpeed
// (not a chaser) can be taken over (takeCar): its vehicle leaves the traffic for the player.
#pragma once

#include "physics.hpp"
#include "fx/particles.hpp"
#include "traffic/driver.hpp"
#include "traffic/lanes.hpp"
#include "traffic/obstacle.hpp"
#include "vehicle.hpp"
#include "vehicle_draw.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

class SpawnView;

namespace traffic {

class Traffic {
public:
    static constexpr int kCars = 20;
    static constexpr float kSpawnNear = 70.0f, kSpawnFar = 200.0f, kDespawn = 260.0f;
    static constexpr float kJunctionPatience = 6.0f;  // s waiting before going anyway
    static constexpr float kCaughtReach = 7.0f, kCaughtTime = 2.0f, kChaserRespawn = 12.0f;
    static constexpr int kTaxiShare = 8;
    static constexpr float kJackSpeed = 8.0f;  // m/s: a car slower than this can be jacked

    Traffic(phys::World& world, std::uint64_t seed) : world_(world), seed_(seed) {}
    ~Traffic();
    Traffic(const Traffic&) = delete;
    Traffic& operator=(const Traffic&) = delete;

    void setLanes(std::shared_ptr<const Lanes> lanes) { lanes_ = std::move(lanes); }
    bool ready() const { return lanes_ != nullptr; }

    // Once per frame before the steps: senses, decides, spawns and removes. `loaded` says
    // whether the colliders under a world xz are in.
    void update(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                const std::vector<Obstacle>& others, float dt, bool deferSpawn = false);
    void populate(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                  std::vector<Obstacle> all, const SpawnView& view, int budget);
    void drive(float dt);  // applies the decisions; before the steps
    // A chaser on the player's tail, or none (the one there turns back into traffic).
    void setChase(bool on);
    void setHostileChase(bool on) { hostileChase_ = on; }
    std::optional<glm::vec3> chaseDoor(glm::vec3 from) const;
    bool boardHostile(glm::vec3 at, int variant);
    bool caught() const { return caught_ >= kCaughtTime; }
    std::optional<glm::vec2> chaser() const;  // where it is
    // A taxi taken over: its vehicle, look, and where its driver gets out (world).
    struct Taken {
        std::unique_ptr<phys::Vehicle> vehicle;
        gen::Model model;
        glm::vec3 paint, door;
        int id;
    };
    // The nearest car within `reach` of `feet` (its footprint) going slower than kJackSpeed.
    std::optional<Taken> takeCar(glm::vec3 feet, float reach);
    void afterStep();
    void ignite(JPH::BodyID id);
    void fires(std::vector<fx::Source>& out) const;

    void draws(float alpha, std::vector<VehicleDraw>& out) const;
    // Each car's driver: the car's model, its body (world) and id.
    struct Seat {
        gen::Model model;
        glm::mat4 body;
        int id;
        float steer;
        int variant = -1;
    };
    void seats(float alpha, std::vector<Seat>& out) const;
    void obstacles(std::vector<Obstacle>& out) const;
    void vehicles(std::vector<phys::Vehicle*>& out) {
        for (Car& c : cars_) out.push_back(c.vehicle.get());
    }
    int count() const { return int(cars_.size()); }
    const Driver* driver(int i) const { return &cars_[std::size_t(i)].driver; }

private:
    struct Car {
        std::unique_ptr<phys::Vehicle> vehicle;
        Driver driver;
        gen::Model model;
        glm::vec3 paint;
        phys::DriveInput input;
        float waiting = 0.0f, wrecked = 0.0f;  // s at a held junction, s tipped or given up
        int id;
        bool chaser = false;
        std::shared_ptr<const Lanes> graph;
        float burning = 0.0f;
        int hostileDriver = -1;
    };
    const Car* chaseCandidate(glm::vec3 from) const;
    static glm::vec3 door(const Car& car);
    static Sense sense(Car& c, const std::vector<Obstacle>& all, int self);
    void spawn(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
               const std::vector<Obstacle>& all, bool chaser, const SpawnView* view = nullptr);

    phys::World& world_;
    std::uint64_t seed_;
    std::shared_ptr<const Lanes> lanes_;
    std::vector<Car> cars_;
    std::unordered_map<std::uint64_t, int> held_;  // junction position -> car id
    std::uint64_t spawned_ = 0;
    bool chase_ = false, hostileChase_ = false;
    float caught_ = 0.0f, lost_ = 1e9f;  // s near the player; s without a chaser
};

}  // namespace traffic
