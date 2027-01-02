                                                                                        
                                                                                             
                                                                                        
                                                                                         
                                                                                        
#pragma once

#include "gen/car.hpp"
#include "physics.hpp"
#include "keyboard_steering.hpp"
#include "skid_keys.hpp"

#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <span>

namespace fx { class Particles; }

namespace phys {

enum class BikePitch { Neutral, Lift, Lower };

inline BikePitch bikePitch(bool up, bool down) {
    // Down pulls back. Keep the two-arrow gesture explicit when both are held.
    return down ? BikePitch::Lift : up ? BikePitch::Lower : BikePitch::Neutral;
}

struct DriveInput {
    float throttle = 0.0f;                            
    float steer = 0.0f;                          
    bool handbrake = false;
    bool keys = false;                                                                        
    bool brake = false;
    bool asphalt = true;                                                                                         
    BikePitch pitch = BikePitch::Neutral;
    float leanSide = 0.f; // Positive towards the rider's left (local +X).
    bool burnout = false;
    float brakePressure = 0.f; // Proportional pedal for traffic, independent of reverse.
    float bucketLift = 0.f; // Positive raises the wheel loader arms.
    bool bareGround = false; // Loose soil, excluding walkways, decks and water.
};

                                                                                       
inline constexpr float kLightFrom = 100.0f / 3.6f, kLightSteer = 0.035f, kLightHold = 0.10f;
inline float keyPrecision(float speed) {
    return glm::smoothstep(19.5f, kLightFrom, std::abs(speed));
}
inline float keyGain(float speed, bool held) {
    return held ? 1.0f : glm::mix(1.0f, kLightSteer, keyPrecision(speed));
}
inline constexpr float kV8PeakRpm = 7500.f;
inline constexpr float kV8PeakTorqueAtPower = 500.f*745.699872f*60.f/(6.283185307f*kV8PeakRpm);
inline float wingLoad(float forwardSpeed) {
    const float speed = std::clamp(forwardSpeed,0.f,100.f);
    return .5f*1.225f*1.05f*speed*speed;
}
inline float resistanceForce(const gen::CarSpec& spec, float speed, bool grounded) {
    const float v = std::abs(speed);
    return .5f * 1.225f * spec.dragArea * v * v +
        (grounded ? spec.rolling * spec.mass * 9.81f * glm::smoothstep(.1f, 1.0f, v) : 0.0f);
}
inline float roadSteeringLimit(float speed, float wheelbase) {
    return std::clamp(std::atan(wheelbase * 9.0f / (speed * speed + 20.0f)) / .6f, .01f, 1.0f);
}
JPH::RefConst<JPH::Shape> carCollisionShape(const gen::CarSpec& spec, float bottom);

class Vehicle {
public:
    static constexpr float kMaxSteer = 0.6f;                                        

                                                                                            
    Vehicle(World& world, const gen::CarSpec& spec, glm::dvec3 pos, float yaw);
    Vehicle(World& world, const gen::CarSpec& spec, glm::dvec3 pos, JPH::Quat rotation);
    ~Vehicle();
    Vehicle(const Vehicle&) = delete;
    Vehicle& operator=(const Vehicle&) = delete;

    void drive(const DriveInput& in, float dt);                                
    void afterStep(fx::Particles* effects = nullptr);

                                                                                          
                                                                             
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
    int gear() const;
    float rpm() const;                                      
    float load() const { return load_; }                                    
    float steering() const { return steer_; }
    float liftAngle() const { return liftAngle_; }
    bool wheelie() const { return rider_.liftTime>0.f && !rider_.stoppie; }
    glm::vec2 riderShift(float alpha=1.f) const {
        auto shift=glm::mix(rider_.priorShift,rider_.shift,alpha);
        if (wheelie()) shift.y=std::max(0.f,shift.y);
        return shift;
    }
    float bikeSlide() const { return rider_.slide; }
    bool bikeDown() const { return rider_.ridingShape!=nullptr; }
    bool riderFalls() const { return rider_.released; }
    bool canRemount() const { return !bikeDown() || remountPosition().has_value(); }
    bool remount();
    bool burningOut() const { return burnout_; }
    bool pushingBike() const {
        return gen::isBike(spec_.model) && !burnout_ &&
               (rider_.pushing || (load_==0.f && forwardSpeed()<-.1f));
    }
    float rearWheelspin() const;
    JPH::BodyID id() const { return body_; }
                                                                                  
    int wheelOnRay(glm::vec3 from, glm::vec3 dir, float maxDist, float* distance=nullptr) const;
    struct WheelHit { Vehicle* car; int wheel; float distance; };
    static std::optional<WheelHit> nearestWheel(std::span<Vehicle* const> cars,glm::vec3 from,glm::vec3 dir,float reach) {
        std::optional<WheelHit> hit;
        for (auto* v:cars)
            if (const int w=v->wheelOnRay(from,dir,reach,&reach);w>=0) hit=WheelHit{v,w,reach};
        return hit;
    }
    void puncture(int wheel);
    static constexpr int kSmokeJ = 12500, kIgniteJ = 20000, kBlastJ = 25000;
    int impactJoules() const { return impactJ_; }
    void bulletHit(int joules) { impactJ_ = std::min(kBlastJ, impactJ_ + joules); }
                                                                                              
                                                        
    void teleport(glm::dvec3 at, std::optional<glm::vec3> forward = {});
    void resume(const Vehicle& old);
    bool flip();
    static constexpr float kUpset = 0.5f;                           
                                                                                           
                                                                                            
                                                                                           
                                                     
    float grip(int wheel) const { return grip_[std::size_t(wheel)]; }
    static constexpr float kFlatRadius = 0.80f;
    static constexpr float kLockAfter = 2.0f;                                             
    static constexpr float kTripSpeed = 4.0f;                                              
    int trips() const { return trips_; }                                      
    bool flat(int wheel) const { return flat_[std::size_t(wheel)]; }
                                                                                      
    void wheelJoints(const glm::mat4& body, glm::mat4* out) const;
    const Vehicle* trailer() const { return trailer_.get(); }
    const gen::CarSpec& spec() const { return spec_; }

private:
    struct Pose {
        glm::dvec3 pos{0.0};
        glm::quat rot{1.0f, 0.0f, 0.0f, 0.0f};
    };
    Pose read() const;
    bool firstFrame_ = true;
    std::optional<glm::dvec3> remountPosition() const;
    std::optional<float> rollingAngle(float speed,int axle) const;
    float carKeyAuthority(const DriveInput& input,float speed,float dt);
    float bikeGrip(const DriveInput& input, float speed, float dt, float throttle);

    void hitch(glm::dvec3 at, float yaw);
    void alignTrailer(glm::dvec3 at, float yaw, float pitch);
    std::unique_ptr<Vehicle> trailer_;
    JPH::Ref<JPH::Constraint> hitch_;
    World& world_;
    gen::CarSpec spec_;
    JPH::BodyID body_;
    JPH::Ref<JPH::VehicleConstraint> constraint_;
    Pose prev_, cur_;
    void configureTireFriction();
    struct TyreTrace {
        glm::dvec3 last{},previous{};
        float smoke=0.f, patch=0.f, slipTime=0.f;
        bool active=false;
    };
    std::array<TyreTrace,4> traces_{};
    std::array<float,4> tyreHeat_{};
    void tyreEffects(fx::Particles* effects,glm::vec3 velocity);
    void setGrip(int wheel, float scale, bool surfaceChanged = false);
    void setLongitudinalGrip(int wheel);
    void trip();
    float landed_ = 0.0f;                                
    std::array<float, 4> suspension_{0.3f, 0.3f, 0.3f, 0.3f};                        
    float tripped_ = 0.0f;                          
    int trips_ = 0, impactJ_ = 0;
    float steer_ = 0.0f, load_ = 0.0f, braking_ = 0.0f;
    bool serviceBrake_ = false, paved_ = true, burnout_ = false;
    bool bareGround_ = false;
    float launchLeft_ = 0.f;
    float liftAngle_=0.f;
    void positionBucket(float angle);
    void setBurnout(bool active);
    bool driveBurnout(const DriveInput& input,float dt,bool surfaceChanged);
    SkidKeys skidKeys_;
    float driveGrip_ = 1.f;
    struct Riding {
        struct {
            float side = 0.f, held = 0.f, gap = 0.f;
            bool reversing = false;
        } keys;
        glm::vec2 priorShift{0.f}, shift{0.f}; // Across and forward from the saddle.
        float launchLean = 0.f;
        glm::vec3 liftCourse{0.f};
        float pressure = 0.f, rate = 0.f, lean = 0.f;
        float liftTime = 0.f, startPitch = 0.f, slide = 0.f, unbalanced = 0.f;
        float liftTarget = 0.f, bumpTime = 0.f, kerbTime = 0.f;
        bool lifted = false, landing = false, braked = false;
        BikePitch latched = BikePitch::Neutral;
        bool stoppie = false, released = false, pushing = false;
        float fallTime = 0.f, driveLimit = 2.f;
        static constexpr float skidRange = 30.f;
        float skidLeft = skidRange, skidSpeed = 0.f;
        JPH::RefConst<JPH::Shape> ridingShape;
    } rider_;
    void steerCar(const DriveInput& input, float speed, float dt);
    void bikeFall();
    void slowFallenBike();
    void backBike(JPH::WheeledVehicleController& controller,float speed,float effort);
    void steerBike(const DriveInput& input, float speed, float dt);
    void moveRider(const DriveInput& input, float dt);
    void trimWheelie(const DriveInput& input, bool power, float dt, float& throttle);
    void balanceBike(const DriveInput& input, float speed, float dt, float& throttle);
    KeyboardSteering roadKeys_;
    float held_ = 0.0f, heldSide_ = 0.0f;
    SteeringAuthority steeringAuthority_;
    SteeringGrip steeringGrip_;
    std::array<float, 4> grip_{1.0f, 1.0f, 1.0f, 1.0f};
    std::array<bool, 4> flat_{};
                                                                                          
    std::array<JPH::WheelSettingsWV*, 4> wheelSettings_{};
};

}                   
