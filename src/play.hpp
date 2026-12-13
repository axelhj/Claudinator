// Third-person play (pure, no GL): the physics world, the colliders of the cells round the
// player (generated on a worker thread, added when done, dropped two cells away), the player's
// capsule, the cars round it (cars.hpp: parked, knocked about, driven) and the follow camera.
// Tab in the app switches between this and the free-fly camera.
// Hits (play_hits.cpp): a car into the player at more than kKnockSpeed throws them as a
// ragdoll for a while, then they get up (input ignored meanwhile); shots along the camera
// knock people over, push cars and flatten tyres; cars that crash are kicked up and aside
// (crash.hpp). The airfields' planes (planes.hpp) are flown much as cars are driven; a crash
// throws the pilot out.
// Cars (play_board.cpp): getting in walks round to the driver's door, opens it (pulling a
// traffic car's driver out first), steps in and shuts it; getting out the reverse
// (boarding.hpp). The player sits at the wheel while driving, and traffic cars near by show
// their drivers.
#pragma once

#include "anim/animator.hpp"
#include "boarding.hpp"
#include "boats.hpp"
#include "bushes.hpp"
#include "camera.hpp"
#include "cars.hpp"
#include "crash.hpp"
#include "crowd/crowd.hpp"
#include "crowd/sidewalks.hpp"
#include "fences.hpp"
#include "car_camera.hpp"
#include "follow_camera.hpp"
#include "physics.hpp"
#include "plan.hpp"
#include "planes.hpp"
#include "trains.hpp"
#include "player.hpp"
#include "traffic/traffic.hpp"
#include "workers.hpp"
#include "weapons.hpp"
#include "gen/interior.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

class Play {
public:
    static constexpr int kColliderRing = 1;  // cells each side of the player's cell
    static constexpr int kDropRing = 2;      // colliders further away are removed
    static constexpr float kCarRange = 7.5f, kCarHeight = 0.5f;  // follow camera in a car (over the roof)
    static constexpr float kKnockSpeed = 3.0f;   // m/s a car knocks the player over at
    static constexpr float kShotRange = 150.0f;  // m
    static constexpr float kShotImpulse = 45.0f; // N s on a person (cars get 20 times that)

    // `people` gives the player's body (variant 0) and the pedestrians' (null = none drawn).
    Play(const town::Plan& plan, const People* people);
    ~Play();

    // The middle of the sidewalk nearest p (within 400 m, clear of every carriageway), or p;
    // yaw turned to run along it (the way nearer the given yaw; camera.hpp's convention).
    static glm::dvec2 onSidewalk(const town::Plan& plan, glm::dvec2 p, float& yaw);

    // Puts the player on the ground at world xz facing `yaw` once its colliders are in.
    void spawn(glm::dvec2 xz, float yaw);
    bool spawnStarter();
    const std::vector<weapons::Table>& weaponTables() const { return supplies_.tables; }
    bool spawnAtStation(int station);
    bool atTicketMachine() const;
    bool toggleInterior();
    const gen::InteriorPlan* interior() const { return interior_ ? &interior_->plan : nullptr; }
    bool insideBuilding() const;
    int interiorFloor() const { return interior_ ? interior_->floor : 0; }
    bool atLift() const;
    bool takeLift(int floor);
    // Streams colliders, steps the physics, moves the player and sets `camera` to follow.
    // look = mouse pixels this frame. Aiming turns the body to the camera and draws the item.
    void update(const phys::PlayerInput& in, glm::vec2 look, float dt, Camera& camera);
    // Populate after the app has chosen the final camera for this frame.
    void populate(const Camera& camera, float aspect, float dt);
    // Item in the hand or at the hip (aiming draws it anyway).
    void toggleHolster() { equipped_ = !equipped_; }
    void setAiming(bool aiming) { aiming_ = aiming && !cars_.driving() && !boating() && !down(); }
    bool aiming() const { return aiming_; }
    // Starts getting into the nearest car within reach (a traffic car slower than
    // Traffic::kJackSpeed: its driver is pulled out), or out of the one driven. False if
    // neither (or while getting in or out).
    bool toggleCar(float reach = Cars::kReach);
    bool boatHelm(glm::dvec3& feet, std::vector<glm::mat4>& joints) const;
    bool hijackBoat() { return boats_.hijack(waterTime_.value_or(float(time_))); }
    const phys::Boat* boat() const { return boats_.driven(); }
    // Getting in or out (the car held on its handbrake); false once seated, or on foot.
    bool boarding() const { return board_ && !board_->seated(); }
    void setDrive(const phys::DriveInput& in) { drive_ = in; }
    bool driving() const { return cars_.driving() && !boarding(); }
    bool flying() const { return planes_.flying(); }
    bool boating() const { return boats_.driven() != nullptr; }
    void setWaterTime(float seconds) { waterTime_ = seconds; }
    void boats(glm::dvec3 eye, float seconds, std::vector<BoatDraw>& out) const {
        boats_.draws(eye, world_.alpha(), seconds, out);
    }
    const auto& wake() const { return boats_.wake(); }
    bool riding() const { return riding_ >= 0; }  // on a train (E by a stopped train's door)
    bool board(float reach);                       // onto a stopped train whose door is within reach
    const Trains& trains() const { return trains_; }
    double time() const { return time_; }  // s of play: the trains' clock
    void setFlight(const phys::FlightInput& in) { planes_.setInput(in); }
    void toggleGear() { planes_.toggleGear(); }      // the Q key
    const phys::Aircraft* plane() const { return planes_.flown(); }  // the one flown, or null
    void planes(std::vector<AircraftDraw>& out) const { planes_.draws(world_.alpha(), out); }
    bool flipCar() { return cars_.flip(); }  // the I key: an upset car back on its wheels
    void setCarView(CarCamera::View v) { carCam_.select(v); }  // keys 5-8 (car_camera.hpp), any vehicle
    // On foot with key 6's view (and not knocked down): the camera at the eyes, the body hidden.
    bool firstPerson() const {
        return (carCam_.view == CarCamera::View::FirstPerson || insideBuilding()) && player_ && !down() && !cars_.driving() && !planes_.flying() && !boating() && riding_ < 0;
    }
    static constexpr float kEyeHeight = 1.62f;  // m over the feet
    bool inTaxi() const { return cars_.drivenModel() == gen::Model::Taxi; }
    std::uint64_t carId() const { return cars_.drivenId(); }  // Cars::kNone on foot
    float carDamage(std::uint64_t id) const { return cars_.damage(id); }
    // Fires along the camera's view if aiming on foot; false if not.
    bool onFoot() const { return player_ && !spawnPending_ && !cars_.driving() && !flying() && !boating() && !riding() && !down(); }
    bool shoot(const Camera& camera, bool held = false);
    void trigger(bool held) { trigger_ = held; }
    void selectWeapon(int group) { if (onFoot() && inventory_.select(group)) equipped_ = true; }
    void cycleWeapon(int direction) { if (onFoot() && inventory_.cycle(direction)) equipped_ = true; }
    const weapons::Inventory& inventory() const { return inventory_; }
    void inheritInventory(const Play& from) { inventory_ = from.inventory_; }
    void weaponDraws(const Camera& camera, std::vector<weapons::Draw>& out, bool playing) const;
    weapons::Id lastWeapon() const { return lastWeapon_; }
    // Fires from the chest at the nearest standing pedestrian within 40 m (--act shoot).
    bool shootNearest();
    // Throws the player as a ragdoll with `vel` (a car hit; --act knock).
    void knockPlayer(glm::vec3 vel);
    // Lying as a ragdoll or getting up: no control.
    bool down() const { return doll_ != nullptr || getUp_ > 0.0f || health_ <= 0.0f; }
    float health() const { return health_; }
    float deathFade() const;
    int deaths() const { return deaths_; }
    void hurtPlayer(float damage);
    bool hitByShot(glm::vec3 from, glm::vec3 dir, float reach, float damage);
    int shotsFired() const { return shots_; }
    std::vector<weapons::Fired> takeHostileShots() { return std::exchange(hostileShots_, {}); }
    // Cars drawn from their bodies, and the parked slots they left (Renderer::setVehicles).
    void vehicles(std::vector<VehicleDraw>& out) const;
    const traffic::Traffic& traffic() const { return traffic_; }
    int pedestrianCount() const { return crowd_ ? crowd_->count() : 0; }
    void setChase(bool on) { traffic_.setChase(on); }  // a chaser on the player's tail
    // Knocked fence panels and where they stood (Renderer::setFences).
    void fences(std::vector<phys::FenceDraw>& out, std::vector<phys::FenceHole>& holes) const {
        fences_.draws(focus_, out, holes);
    }
    std::size_t fencePanels() const { return fences_.count(); }
    // Smoke and fire (Renderer::setParticles).
    const std::vector<fx::Particle>& particles() const { return particles_.all(); }
    static constexpr float kBlastReach = 9.0f;  // m: a car blowing up knocks the player over
    static constexpr glm::vec2 kWind{1.6f, 0.7f};  // m/s: smoke drifts with it
    // Cars blown up so far (sounds), and how many the player was in.
    const std::vector<glm::dvec3>& blasts() const { return blasts_; }
    int blownUp() const { return blownUp_; }
    // Bushes pushed aside (Renderer::setBends), nearest first.
    std::vector<phys::BushBend> bends() const {
        std::vector<phys::BushBend> out;
        bushes_.bends(focus_, 8, out);
        return out;
    }
    std::vector<glm::vec3> takeKnocks() { return fences_.takeKnocks(); }  // panels knocked (sounds)
    const phys::Vehicle* car() const { return cars_.driven(); }          // the one driven, or null
    // Appends the pedestrians to draw (Crowd::draws), and the drivers in traffic cars within
    // kDriversShown (and one being pulled out).
    void walkers(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints) const;
    static constexpr float kDriversShown = 80.0f;
    const crowd::Crowd* crowd() const { return crowd_ ? &*crowd_ : nullptr; }
    const std::vector<glm::dvec3>& hiddenCars() const { return cars_.hidden(); }
    // The body to draw: feet (world) and joint matrices relative to them; false if none.
    bool body(glm::dvec3& feet, std::vector<glm::mat4>& joints) const;
    const anim::Animator* animator() const { return animator_ ? &*animator_ : nullptr; }

    bool spawned() const { return player_ != nullptr; }
    bool onGround() const { return player_ && player_->onGround(); }
    // Spawned, standing, and no colliders on the way (shots wait for it).
    bool settled() const;
    bool controllable() const;
    glm::vec3 drawnFeet() const;
    glm::vec3 focus() const { return focus_; }  // the player, or the car they drive
    float yaw() const { return player_ ? player_->yaw() : 0.0f; }
    float speed() const;  // m/s of whatever carries the player (car, plane, train) or on foot
    std::size_t colliderCells() const { return cells_.size(); }
    phys::World& world() { return world_; }

private:
    struct Cell {
        grid::CellCoord cell;
        bool loaded = false;
        std::vector<JPH::BodyID> bodies;
        std::vector<JPH::BodyID> buildingBodies;
        std::vector<gen::Placement> buildings;
    };
    struct ActiveInterior {
        gen::InteriorPlan plan;
        JPH::BodyID replaced;
        std::vector<JPH::BodyID> bodies;
        grid::CellCoord cell;
        int floor = 0;
    };
    void closeInterior();
    bool openInterior(glm::vec2 input);
    void updateInterior(const phys::PlayerInput& input);
    std::optional<ActiveInterior> interior_;
    void streamColliders(glm::dvec2 at, bool submit = true);  // submit: ask for missing cells
    bool loaded(glm::dvec2 at) const;
    bool fire(glm::vec3 from, glm::vec3 dir, bool held = false);
    void addWeaponTableCollider(const weapons::Table& table);
    void strike(glm::vec3 from, glm::vec3 dir, const weapons::Spec& spec, bool flame);
    void updateWeapons(float dt);
    void updateCrowd(glm::vec3 focus, glm::vec2 aim, const std::vector<traffic::Obstacle>& cars, float dt);
    void rocketBurst(glm::vec3 at);
    void updateHealth(float dt);
    void updateFireDamage(const std::vector<fx::Source>& fires, float dt);
    void stepPlayer(const phys::PlayerInput& input);
    void hitByCar(const std::vector<traffic::Obstacle>& moving);
    // Moving cars and the player push bushes aside; the driven car loses a little speed.
    void pushBushes(const std::vector<traffic::Obstacle>& moving, const phys::Vehicle* car, float dt);
    void updateDoll(float dt);
    void explosions();  // a fireball; the driver thrown out, anyone near knocked over
    void clearBoarding();
    void updateGraphs(glm::dvec2 at);
    void updateBoarding(float dt);  // play_board.cpp
    // `pose` (joints relative to the feet, facing -z) placed at `p` in the car's `body` (world).
    static void inCar(const glm::mat4& body, const boarding::Person& p, const std::vector<glm::mat4>& pose,
                      glm::dvec3& feet, std::vector<glm::mat4>& out);
    struct SittingPose {
        std::vector<glm::mat4> nodes;
        float crown = 0.0f;
    };
    const SittingPose& sitting(int variant) const;
    void atWheel(gen::Model model, float steer, int variant, const glm::mat4& body,
                 glm::dvec3& feet, std::vector<glm::mat4>& out) const;
    boarding::Person boardPose(const glm::mat4& body) const;
    void boardingSkin(const boarding::Person& person, std::vector<glm::mat4>& skin) const;
    static int driverLook(int car);  // a traffic car's driver's variant

    const town::Plan& plan_;
    const People* people_;
    phys::World world_;
    std::unique_ptr<phys::Player> player_;
    Cars cars_{world_};  // after world_: its bodies go first
    Planes planes_{world_, plan_};
    sea::Boats boats_{world_, plan_};
    std::optional<float> waterTime_;
    Trains trains_{plan_.railway()};
    double time_ = 0.0;
    int riding_ = -1;  // the train the player rides
    glm::vec2 rideLook_{0.0f};
    void trainCamera(glm::vec2 look, float dt, Camera& camera);
    void vehicleCamera(glm::vec2 look, float dt, const CarCamera::Cast& cast, Camera& camera);
    phys::Fences fences_{world_};
    phys::Bushes bushes_;
    fx::Particles particles_;
    std::vector<glm::dvec3> blasts_;
    int blownUp_ = 0;
    glm::vec3 focus_{0.0f};  // the player or the car driven
    traffic::Traffic traffic_;
    struct GraphWindow {
        glm::ivec2 cell;
        traffic::Lanes lanes, walks;
    };
    std::future<GraphWindow> graphPending_;
    std::optional<glm::ivec2> graphAt_;
    std::future<traffic::Lanes> lanes_, walks_;  // built on their own threads at the start
    std::optional<crowd::Crowd> crowd_;          // needs the people
    phys::DriveInput drive_;
    FollowCamera follow_;
    glm::dvec3 followOrigin_{0.0};
    CarCamera carCam_;
    bool spawnPending_ = false;
    glm::dvec2 spawnAt_{0.0};
    float spawnYaw_ = 0.0f;
    std::optional<float> spawnFloor_;
    int settledSteps_ = 0;
    float populationBoost_ = 0.0f;
    std::optional<anim::Animator> animator_;
    bool equipped_ = false, aiming_ = false;
    float lastYaw_ = 0.0f;
    std::unique_ptr<phys::Ragdoll> doll_;  // the player's, while knocked over
    float dollTime_ = 0.0f, getUp_ = 0.0f;
    bool upFront_ = false;
    float health_ = 1.0f, deathAge_ = 0.0f, fadeIn_ = 0.0f;
    int deaths_ = 0;
    int shots_ = 0;
    weapons::Id lastWeapon_ = weapons::Id::Pistol;
    weapons::Inventory inventory_;
    weapons::Supply supplies_ = weapons::supplies(plan_);
    std::optional<weapons::Starter> starter_;
    struct Rocket { glm::vec3 at, dir; float remaining; };
    std::vector<Rocket> rockets_;
    std::vector<weapons::Fired> hostileShots_;
    bool trigger_ = false;
    float barrelAngle_ = 0.0f;
    std::optional<boarding::Sequence> board_;  // while in a car (or getting in or out)
    bool boardingStarted_ = false;
    int jacked_ = -1;                          // the variant of a driver being pulled out
    std::optional<anim::Animator> jackedAnim_;
    mutable std::vector<SittingPose> sitting_;
    phys::CrashKicks kicks_;
    std::unordered_map<std::uint64_t, Cell> cells_;
    std::mutex doneMutex_;
    std::vector<gen::CellColliders> done_;  // written by the worker under doneMutex_
    Workers workers_{1};  // last: its thread stops before the members it writes are freed
};
