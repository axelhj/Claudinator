// A flyable aircraft (pure, Jolt): a dynamic body (the fuselage and wing boxes) moved by an
// arcade flight model and sprung landing gear.
// - Lift grows with the square of the airspeed and the angle of attack (stalling past about
//   17°); drag balances full thrust at the craft's top speed; a keel force kills sideslip.
// - The controls command turn rates (pitch, roll, yaw), their authority growing with
//   (airspeed / take-off speed)², held when let go (the wings slowly level); the nose
//   weathervanes into the airflow and is pushed down near the stall.
// - The gear (nose and two mains) are springs cast straight down onto the higher of the
//   static colliders and the island's ground or the sea (so it lands where colliders are not in yet),
//   with side grip, rolling drag, nose-wheel steering on the rudder and brakes on the mains.
// - A helicopter (gen::Craft::Heli) instead: the rotor spools up while piloted; W / S ask
//   for a climb of up to kHeliClimb or a sink of up to kHeliSink (held level when let go), the
//   arrows tilt it (kHeliTiltRate) up to kHeliTilt, and let go it holds the tilt it has (no
//   return to a hover), A / D turn it; drag balances the thrust at full tilt at its top speed.
//   It sits on skids (the gear, never up).
// - Let go, a plane holds its attitude too (no wing levelling); its nose turns no faster than
//   its lift (up to maxG) can turn its path, so at speed it can't swing round off its course.
// - It crashes on a hard stop (something hit), on the gear bottoming out sinking fast, or
//   when the nose, tail, a wing tip or the belly meets the ground fast; a wreck slides to rest.
#pragma once

#include "gen/aircraft.hpp"
#include "physics.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>
#include <array>
#include <glm/gtc/quaternion.hpp>

namespace phys {

namespace tag {
inline constexpr std::uint64_t kAircraft = 4ull << 56;
}

struct FlightInput {
    float throttle = 0.0f;  // -1 .. 1: the lever down / up (W / S)
    float pitch = 0.0f;     // -1 nose down .. 1 nose up
    float roll = 0.0f;      // -1 left .. 1 right
    float rudder = 0.0f;    // -1 left .. 1 right (and the nose wheel)
    bool brake = false;     // wheel brakes; the airbrake in the air
    bool aerobatic = false;  // hold Shift for body-axis cyclic rates
    bool piloted = false;   // someone at the controls (a helicopter's rotor spins up)
};

class Aircraft {
public:
    static constexpr float kCrashStop = 15.0f;   // m/s lost in one step: something hit
    static constexpr float kCrashSink = 6.0f;    // m/s down as the gear bottoms out
    static constexpr float kCrashScrape = 25.0f; // m/s along the ground as the body touches it
    static constexpr float kHeliClimb = 8.0f;    // m/s up at full collective
    static constexpr float kHeliSink = 16.0f;    // m/s down at the lowest
    static constexpr float kHeliTiltRate = 0.7f;  // rad/s at full stick
    static constexpr float kHeliTilt = 0.5f;     // rad of pitch or bank at full stick
    // At world `pos` (the model origin, on its wheels), turned `yaw` (model +z -> (sin, 0, cos)).
    Aircraft(World& world, gen::Craft craft, const terrain::Island& island, glm::dvec3 pos, float yaw);
    ~Aircraft();
    Aircraft(const Aircraft&) = delete;
    Aircraft& operator=(const Aircraft&) = delete;

    void fly(const FlightInput& in, float dt);  // once a frame, before the steps
    void afterStep();                           // after each World::step: forces for the next
    void toggleGear();                          // only off the ground

    glm::mat4 body(float alpha) const;          // model space -> world
    glm::vec3 position() const { return glm::vec3(cur_.pos); }
    glm::dvec3 precisePosition(float alpha = 1.0f) const { return glm::mix(prev_.pos, cur_.pos, double(alpha)); }
    glm::vec3 velocity() const;
    glm::vec3 forward() const { return cur_.rot * glm::vec3(0.0f, 0.0f, 1.0f); }
    float throttle() const { return throttle_; }  // a helicopter: the rotor's spool, 0 .. 1
    float power() const { return heli() ? collective_ : throttle_ - reverse_; }
    float gear() const { return gear_; }        // 1 down .. 0 up
    bool onGround() const { return wheels_ > 0; }
    bool crashed() const { return crashed_; }
    float altitude() const { return altitude_; }  // m from the ground under it
    bool heli() const { return craft_ == gen::Craft::Heli; }
    float propAngle() const { return prop_; }
    glm::dvec3 worldPoint(glm::vec3 local) const { return cur_.pos + glm::dvec3(cur_.rot * local); }
    glm::dvec3 door() const;                     // where the pilot steps out (world, on the ground)
    gen::Craft craft() const { return craft_; }
    const gen::CraftSpec& spec() const { return spec_; }
    glm::vec3 rollCentre() const;              // model-space centre of mass
    JPH::BodyID id() const { return body_; }
    static constexpr float kFlatRadius = 0.55f;
    int wheelOnRay(glm::vec3 from, glm::vec3 dir, float& distance) const;
    void puncture(int wheel);
    bool flat(int wheel) const { return flat_[std::size_t(wheel)]; }

private:
    struct Pose {
        glm::dvec3 pos{0.0};
        glm::quat rot{1.0f, 0.0f, 0.0f, 0.0f};
    };
    Pose read() const;
    float groundAt(glm::dvec3 p) const;  // the higher of the colliders and the island under p
    void gearForces();
    void aero();
    void rotor();  // a helicopter's aero
    void probes();
    World& world_;
    const terrain::Island& island_;
    gen::Craft craft_;
    gen::CraftSpec spec_;
    JPH::BodyID body_;
    Pose prev_, cur_;
    glm::vec3 lastVel_{0.0f};
    FlightInput in_;
    float throttle_ = 0.0f, gear_ = 1.0f, prop_ = 0.0f, altitude_ = 0.0f;
    float collective_ = .5f, reverse_ = 0.0f, rudder_ = 0.0f;
    int wheels_ = 0;
    bool crashed_ = false, gearDown_ = true;
    std::array<bool, gen::kCraftWheels> flat_{};
};

}  // namespace phys
