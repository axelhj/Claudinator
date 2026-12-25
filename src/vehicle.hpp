                                                                                        
                                                                                             
                                                                                        
                                                                                         
                                                                                        
#pragma once

#include "gen/car.hpp"
#include "physics.hpp"
#include "keyboard_steering.hpp"

#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>

namespace phys {

struct DriveInput {
    float throttle = 0.0f;                            
    float steer = 0.0f;                          
    bool handbrake = false;
    bool keys = false;                                                                        
    bool brake = false;
    bool asphalt = true;                                                                                         
};

                                                                                       
inline constexpr float kLightFrom = 100.0f / 3.6f, kLightSteer = 0.035f, kLightHold = 0.10f;
inline float keyPrecision(float speed) {
    return glm::smoothstep(19.5f, kLightFrom, std::abs(speed));
}
inline float keyGain(float speed, bool held) {
    return held ? 1.0f : glm::mix(1.0f, kLightSteer, keyPrecision(speed));
}
inline float keyLimit(float speed, bool held) {
    const float v = std::abs(speed);
    return held ? 1.0f / (1.0f + v * v / 625.0f)
                : 1.0f / (1.0f + v * 0.02f + (v / 13.0f) * (v / 13.0f));
}

inline float resistanceForce(const gen::CarSpec& spec, float speed, bool grounded) {
    const float v = std::abs(speed);
    return .5f * 1.225f * spec.dragArea * v * v +
        (grounded ? spec.rolling * spec.mass * 9.81f * glm::smoothstep(.1f, 1.0f, v) : 0.0f);
}
inline float roadSteeringLimit(float speed, float wheelbase, float lateralAccel = 9.0f) {
    return std::clamp(std::atan(wheelbase * lateralAccel / (speed * speed + 20.0f)) / .6f, .01f, 1.0f);
}
inline float roadKeySteeringLimit(float speed, float wheelbase) {
    // Give highway turns a firmer lateral acceleration target while keeping the town-speed calibration.
    const float highway = glm::smoothstep(70.0f / 3.6f, 100.0f / 3.6f, std::abs(speed));
    return std::min(1.0f, roadSteeringLimit(speed, wheelbase, glm::mix(9.0f, 11.25f, highway)) + 0.08f);
}
JPH::RefConst<JPH::Shape> carCollisionShape(const gen::CarSpec& spec, float bottom);

class Vehicle {
public:
    static constexpr float kMaxSteer = 0.6f;                                        

                                                                                            
    Vehicle(World& world, const gen::CarSpec& spec, glm::dvec3 pos, float yaw);
    ~Vehicle();
    Vehicle(const Vehicle&) = delete;
    Vehicle& operator=(const Vehicle&) = delete;

    void drive(const DriveInput& in, float dt);                                
    void afterStep();                                                     

                                                                                          
                                                                             
    glm::mat4 body(float alpha, glm::dvec3 origin = {}) const;
    glm::vec2 renderSway() const;
    glm::mat4 visualBody(float alpha, glm::dvec3 origin = {}) const;
    std::array<glm::mat4, 4> wheels() const;
    glm::vec3 position() const { return glm::vec3(cur_.pos); }
    glm::dvec3 precisePosition(float alpha = 1.0f) const { return glm::mix(prev_.pos, cur_.pos, double(alpha)); }
    glm::vec3 velocity() const;
    float forwardSpeed() const;                           
    float heading() const;                                             
    int wheelsOnGround() const;
    float rpm() const;                                      
    float load() const { return load_; }                                    
    float steering() const { return steer_; }                                          
    JPH::BodyID id() const { return body_; }
                                                                                  
    int wheelOnRay(glm::vec3 from, glm::vec3 dir, float maxDist) const;
    void puncture(int wheel);
                                                                                              
                                                        
    bool flip();
    static constexpr float kUpset = 0.5f;                           
                                                                                           
                                                                                            
                                                                                           
                                                     
    float grip(int wheel) const { return grip_[std::size_t(wheel)]; }
    static constexpr float kFlatRadius = 0.62f;                                              
    static constexpr float kLockAfter = 2.0f;                                             
    static constexpr float kTripSpeed = 4.0f;                                              
    int trips() const { return trips_; }                                      
    bool flat(int wheel) const { return flat_[std::size_t(wheel)]; }
                                                                                      
    void wheelJoints(const glm::mat4& body, glm::mat4* out) const;
    const gen::CarSpec& spec() const { return spec_; }

private:
    struct Pose {
        glm::dvec3 pos{0.0};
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
    float landed_ = 0.0f;                                
    std::array<float, 4> suspension_{0.3f, 0.3f, 0.3f, 0.3f};                        
    float tripped_ = 0.0f;                          
    int trips_ = 0;
    float steer_ = 0.0f, load_ = 0.0f, braking_ = 0.0f;
    bool serviceBrake_ = false;
    KeyboardSteering roadKeys_;
    float held_ = 0.0f, heldSide_ = 0.0f;
    float fullLockHold_ = 0.0f, fullLockSpeed_ = 0.0f, unlockedSteering_ = 0.0f;
    std::array<float, 4> grip_{1.0f, 1.0f, 1.0f, 1.0f};
    std::array<bool, 4> flat_{};
                                                                                          
    std::array<JPH::WheelSettingsWV*, 4> wheelSettings_{};
};

}                   
