// A traffic driver (pure): follows a route over the lane graph and turns what the car senses
// into a phys::DriveInput. States:
//   Cruise   lane speed, slower for bends ahead and links (turns) by braking distance;
//   Follow   the car ahead sets the speed (keeps a gap of 2 s plus 5 m);
//   Yield    the junction ahead is held by another car: stop at the end of the lane;
//   Crashed  tipped over, knocked off the route or stopped dead: handbrake a while;
//   Recover  back up, steering away, then
//   Rejoin   onto the nearest lane going its way (Cruise), or stay Crashed if there is none.
//   Chase    (a mission's chaser, chase()) within kChaseDirect of its quarry: straight at it,
//            off the lanes. Further off it takes the lanes, at each choice the one ending
//            nearest the quarry, at kChaseSpeed whatever the lane, and ignores other cars and
//            junction holds.
// Steering is pure pursuit of a point ahead on the route.
#pragma once

#include "rng.hpp"
#include "traffic/lanes.hpp"
#include "vehicle.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <deque>
#include <optional>

namespace traffic {

enum class DriverState : std::uint8_t { Cruise, Follow, Yield, Crashed, Recover, Rejoin, Chase };

struct Sense {
    glm::vec2 pos{0.0f};            // world xz
    glm::vec2 forward{0.0f, 1.0f};  // unit, the car's +z in xz
    float speed = 0.0f;             // along forward
    bool upright = true;
    float gap = 1e9f;               // m of free road ahead (bumper to bumper)
    float gapSpeed = 0.0f;          // speed of what is there, along forward
    bool junctionHeld = false;      // the node ahead is held by another car
};

class Driver {
public:
    static constexpr float kLateralAccel = 3.0f;  // m/s^2 in bends
    static constexpr float kBrake = 3.5f;         // m/s^2 planned braking
    static constexpr float kCrashTime = 2.5f, kRecoverTime = 1.5f, kStuckTime = 4.0f;
    static constexpr float kChaseSpeed = 26.0f, kChaseLateral = 6.0f;  // m/s, m/s^2
    static constexpr double kChaseDirect = 35.0;                       // m

    Driver(const Lanes& lanes, int lane, double s, float wheelbase, std::uint64_t seed);
    phys::DriveInput update(const Sense& in, float dt);
    // Hunts `quarry` (world xz) from now on; nullopt drives as traffic again.
    void chase(std::optional<glm::dvec2> quarry) { quarry_ = quarry; }
    bool chasing() const { return quarry_.has_value(); }

    DriverState state() const { return state_; }
    int lane() const { return lane_; }
    double along() const { return s_; }
    // The node the car is heading into through a link (degree > 2), or -1; and how far the
    // end of the current lane is.
    int nextJunction() const;
    double toLaneEnd() const;
    // The route's point `d` metres ahead of the car's place on it.
    glm::dvec2 ahead(double d);
    float targetSpeed() const { return target_; }

private:
    int following(std::size_t k);  // the k-th lane after the current one (chosen as needed)
    void track(glm::dvec2 pos);    // moves s_ (and lane_) to the car's place
    float plannedSpeed();
    bool rejoin(glm::dvec2 pos, glm::vec2 forward);  // onto the nearest lane its way
    // Pure pursuit of `to`, `look` metres off along the way, at speed v.
    phys::DriveInput steerAt(glm::dvec2 to, float look, const Sense& in, float v) const;
    void enter(DriverState s) { state_ = s, timer_ = 0.0f; }

    const Lanes* lanes_;
    int lane_;
    double s_;
    float wheelbase_;
    Rng rng_;
    std::deque<int> next_;  // chosen lanes after lane_
    DriverState state_ = DriverState::Cruise;
    float timer_ = 0.0f, stuck_ = 0.0f, lastSpeed_ = 0.0f, target_ = 0.0f;
    float awaySteer_ = 0.0f;
    std::optional<glm::dvec2> quarry_;
};

}  // namespace traffic
