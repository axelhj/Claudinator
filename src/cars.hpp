// Cars round the player (pure, Jolt): the parked cars of the collider cells as movable boxes
// that sleep until something touches them, and the cars the player has driven (phys::Vehicle).
// A parked car that has moved, or was taken to drive, is drawn from its body instead of its
// instance (Renderer::setVehicles), and its slot (world position) is hidden in the instancing.
// Moved parked cars go back to their slots when their cell's colliders are dropped; driven
// cars stay until they are kFarAway from the player (then their slot fills again).
// Driven cars take damage from crashes (hurt) and are wrecked at 1, or after lying on their
// side or roof for kTippedTime; a mission keeps track of one by its id. A crash at over
// kSmokeSpeed sets one smoking, thicker and thicker, and kFireAfter later it burns (fires());
// kBurnTime after that it explodes (takeBlasts): thrown up and spun, left a burnt shell that
// smokes on and cannot be got into.
#pragma once

#include "fx/particles.hpp"
#include "gen/colliders.hpp"
#include "physics.hpp"
#include "traffic/obstacle.hpp"
#include "vehicle.hpp"
#include "vehicle_draw.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

class Cars {
public:
    static constexpr float kReach = 1.6f;      // m from the car's side to get in
    static constexpr float kFarAway = 400.0f;  // m: driven cars left this far are removed
    static constexpr float kWreck = 40.0f;     // m/s of crash speeds (each less 4) that wreck a car
    static constexpr float kTippedTime = 2.0f; // s on its side or roof
    static constexpr float kSmokeSpeed = 30.0f;  // m/s closing speed: the engine smokes
    static constexpr float kFireAfter = 8.0f;    // s of smoke before it catches fire
    static constexpr float kBurnTime = 7.0f;     // s of fire before it explodes
    static constexpr std::uint64_t kNone = ~std::uint64_t(0);

    explicit Cars(phys::World& world) : world_(world) {}
    ~Cars();
    Cars(const Cars&) = delete;
    Cars& operator=(const Cars&) = delete;

    void addCell(const gen::CellColliders& c);
    void dropCell(grid::CellCoord cell);

    // Gets into the nearest car within kReach of `feet` (a parked one becomes drivable);
    // false if none is near.
    bool enter(glm::vec3 feet, float reach = kReach);
    // Gets out: where the driver stands (left of the car, on the ground below).
    glm::vec3 leave();
    bool driving() const { return driving_ >= 0; }
    int drivingIndex() const { return driving_; }  // its place among draws()' first entries
    bool flip() { return driving() && driven_[std::size_t(driving_)].vehicle->flip(); }  // the I key
    // Takes a car from elsewhere (a taxi from the traffic) and drives it.
    void adopt(std::unique_ptr<phys::Vehicle> vehicle, gen::Model model, glm::vec3 paint);
    gen::Model drivenModel() const { return driving() ? driven_[std::size_t(driving_)].model : gen::Model::Count; }
    const phys::Vehicle* driven() const { return driving() ? driven_[std::size_t(driving_)].vehicle.get() : nullptr; }

    void drive(const phys::DriveInput& in, float dt);  // before a frame's steps
    void afterStep();                                  // after each step
    // Once per frame: notes parked cars that started moving, drops driven cars far from `focus`.
    void update(glm::vec3 focus);

    // Once per frame: the crashes of the frame's steps damage the driven cars in them.
    void ignite(JPH::BodyID id);
    void hurt(const std::vector<phys::Crash>& crashes, float dt);
    std::uint64_t drivenId() const { return driving() ? driven_[std::size_t(driving_)].slot : kNone; }
    // 0 unhurt .. 1 wrecked; 1 for a car that is gone.
    float damage(std::uint64_t id) const;
    // Smoke and fire from the driven cars' engines; s since each began to smoke (< 0: not).
    void fires(std::vector<fx::Source>& out) const;
    float smoking(std::uint64_t id) const;
    struct Blast {
        glm::vec3 at{0.0f};
        std::uint64_t id = kNone;
        bool driven = false;  // the player was in it (they are out now, at `out`)
        glm::vec3 out{0.0f};
    };
    std::vector<Blast> takeBlasts() { return std::exchange(blasts_, {}); }

    void draws(float alpha, std::vector<VehicleDraw>& out) const;
    // The driven cars' vehicles (shots at their tyres).
    void vehicles(std::vector<phys::Vehicle*>& out) {
        for (Driven& d : driven_) out.push_back(d.vehicle.get());
    }
    // Driven and knocked cars, for traffic to keep clear of.
    void obstacles(std::vector<traffic::Obstacle>& out) const;
    // Slots whose instance is not drawn (world positions); changes when a car moves or goes.
    const std::vector<glm::dvec3>& hidden() const { return hidden_; }

private:
    struct Parked {
        gen::Plant plant;      // pos in world (xz relative to nothing: world), see addCell
        glm::dvec3 slot;       // world
        JPH::BodyID body;
        bool moved = false;
    };
    struct Driven {
        std::unique_ptr<phys::Vehicle> vehicle;
        gen::Model model;
        glm::vec3 paint;
        std::uint64_t slot;
        std::optional<glm::dvec3> slotPosition;
        float damage = 0.0f, tipped = 0.0f;
        float smoke = -1.0f;  // s since a crash over kSmokeSpeed; < 0: none
        bool burnt = false;   // exploded
    };
    static std::uint64_t slotKey(glm::dvec3 p);
    int promote(Parked p);
    void refreshHidden();
    void explode(Driven& d);

    phys::World& world_;
    std::unordered_map<std::uint64_t, std::vector<Parked>> cells_;  // by cell key
    std::vector<Driven> driven_;
    std::vector<Blast> blasts_;
    std::unordered_set<std::uint64_t> taken_;  // slots of driven cars
    std::vector<glm::dvec3> hidden_;
    int driving_ = -1;
    std::uint64_t adopted_ = 0;
};
