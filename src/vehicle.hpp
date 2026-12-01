// A drivable car (pure, Jolt): a dynamic box body over four raycast-free wheels (a Jolt
// VehicleConstraint with a WheeledVehicleController, front-wheel steering, all-wheel brakes,
// handbrake on the rear). Sized from gen::CarSpec. The body's origin is the car model's
// origin (front +z, standing on y = 0), so the drawn mesh uses the body transform as is.
// A shot tyre goes flat: a smaller radius (the car sags on that corner) with less grip.
#pragma once

#include "gen/car.hpp"
#include "physics.hpp"

#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>

namespace phys {

struct DriveInput {
    float throttle = 0.0f;  // -1 reverse .. 1 forward
    float steer = 0.0f;     // -1 left .. 1 right
    bool handbrake = false;
    bool keys = false;      // steer from keys (on or off): light at speed till held (keyGain)
    bool brake = false;     // hold all four brakes while boarding
};

// Keyboard steering at highway speed (fading in from 70 km/h to kLightFrom): a key steers
// slightly at first (kLightSteer: about 0.5 g at 25 m/s, a quarter would already saturate the
// front tyres), from kLightStart s turns in faster and faster, and is full once held
// kLightHold s, so taps make small corrections. Never at town speeds. Vehicle::drive starts a
// key pressed the other way within kLightHold s of the last at full (counter-steering).
inline constexpr float kLightFrom = 23.0f, kLightSteer = 0.08f, kLightStart = 0.1f, kLightHold = 0.5f;
inline float keyGain(float speed, float held) {
    const auto clamp01 = [](float t) { return t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t; };
    const float l = clamp01((std::abs(speed) - 19.5f) / (kLightFrom - 19.5f));
    const float light = l * l * (3.0f - 2.0f * l);  // 70 km/h: none, kLightFrom: all
    const float t = clamp01((held - kLightStart) / (kLightHold - kLightStart));
    return 1.0f - light * (1.0f - kLightSteer) * (1.0f - t * t);  // accelerating to full
}

// Keyboard steering's lock (of kMaxSteer): narrowed with speed so a quick turn keeps the front
// near its peak slip (5 deg; about 18 deg at 40 km/h, 12 at 58, 6.6 at 90), until the key has
// been held kLightHold s; then it opens to the full lock within kOpenTime s more, easing in.
inline constexpr float kOpenTime = 0.25f;
inline float keyLimit(float speed, float held) {
    const float v = std::abs(speed);
    const float narrow = 1.0f / (1.0f + v * 0.02f + (v / 13.0f) * (v / 13.0f));
    const float t = std::min(std::max((held - kLightHold) / kOpenTime, 0.0f), 1.0f);
    return narrow + (1.0f - narrow) * t * t * (3.0f - 2.0f * t);
}

class Vehicle {
public:
    static constexpr float kMaxSteer = 0.6f;  // rad at walking pace, less when fast

    // At world `pos` (the model origin), turned `yaw` about +y (model +z -> (sin, 0, cos)).
    Vehicle(World& world, const gen::CarSpec& spec, glm::vec3 pos, float yaw);
    ~Vehicle();
    Vehicle(const Vehicle&) = delete;
    Vehicle& operator=(const Vehicle&) = delete;

    void drive(const DriveInput& in, float dt);  // before the steps of a frame
    void afterStep();                            // after each World::step

    // Body (model space -> world) between the last two steps; wheels relative to the body
    // (front-left, front-right, rear-left, rear-right, gen::carWheel space).
    glm::mat4 body(float alpha) const;
    std::array<glm::mat4, 4> wheels() const;
    glm::vec3 position() const { return cur_.pos; }
    glm::vec3 velocity() const;
    float forwardSpeed() const;  // m/s along the car's +z
    float heading() const;       // Camera yaw of the car's +z (0 = -z)
    int wheelsOnGround() const;
    float rpm() const;                       // the engine's
    float load() const { return load_; }     // the throttle asked for, 0..1
    float steering() const { return steer_; }  // the wheel, -1 left .. 1 right (eased)
    JPH::BodyID id() const { return body_; }
    // The wheel the ray from `from` along unit `dir` meets within maxDist, or -1.
    int wheelOnRay(glm::vec3 from, glm::vec3 dir, float maxDist) const;
    void puncture(int wheel);
    // An upset car (on its side or roof, nearly still) gets one strong hop and roll back onto
    // its wheels (the I key). False if it is not upset.
    bool flip();
    static constexpr float kUpset = 0.5f;  // up.y under this: upset
    // Side grip of a wheel now, times its own (1 = full): speed takes up to a third of the
    // front's (understeer), power through a turn up to a third of the rear's, the handbrake
    // the rear's, and braking for over 2 s more and more of all four (most of the front's;
    // from about 40 m/s the rear's more: oversteer).
    float grip(int wheel) const { return grip_[std::size_t(wheel)]; }
    static constexpr float kFlatRadius = 0.62f;  // of the wheel's: what a flat tyre rolls on
    static constexpr float kLockAfter = 2.0f;  // s of hard braking before the wheels lock
    static constexpr float kTripSpeed = 4.0f;  // m/s sideways: a kerb struck trips the car
    int trips() const { return trips_; }       // kerbs struck sideways so far
    bool flat(int wheel) const { return flat_[std::size_t(wheel)]; }
    // Its wheel joints for drawing (body * wheels()), a flat tyre's marked (setFlat).
    void wheelJoints(const glm::mat4& body, glm::mat4* out) const;
    const gen::CarSpec& spec() const { return spec_; }

private:
    struct Pose {
        glm::vec3 pos{0.0f};
        glm::quat rot{1.0f, 0.0f, 0.0f, 0.0f};
    };
    Pose read() const;

    World& world_;
    gen::CarSpec spec_;
    JPH::BodyID body_;
    JPH::Ref<JPH::VehicleConstraint> constraint_;
    Pose prev_, cur_;
    void setGrip(int wheel, float scale);
    void trip();
    float landed_ = 0.0f;   // s left of a landing (trip)
    std::array<float, 4> suspension_{0.3f, 0.3f, 0.3f, 0.3f};  // last step's lengths
    float tripped_ = 0.0f;  // s before another trip
    int trips_ = 0;
    float steer_ = 0.0f, load_ = 0.0f, braking_ = 0.0f;
    float held_ = 0.0f, heldSide_ = 0.0f;  // how long the steering key has been held, which way
    float lastSide_ = 0.0f, released_ = 1e9f;  // the last key's way, s since it was let go
    std::array<float, 4> grip_{1.0f, 1.0f, 1.0f, 1.0f};
    std::array<bool, 4> flat_{};
    // Our wheels' settings (kept alive by constraint_), changed when a tyre is punctured.
    std::array<JPH::WheelSettingsWV*, 4> wheelSettings_{};
};

}  // namespace phys
